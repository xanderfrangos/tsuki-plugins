// The scaler for Linux: the same two plugins in one library as plugin.cpp, and the
// same passes with the same numbers from recipe.h. gpu.h runs them, with OpenGL or
// Vulkan.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "gpu.h"

namespace {
LiveSettings live{"core.video-draw.xanderfrangos.scaler"};
enum { SCALER_LARGER = 1, SCALER_HDR = 4, SCALER_HAS_LS1 = 8 }; // for the in-stream menu, as in plugin.cpp
std::atomic<uint32_t> state{0};

struct Frame { uint32_t sequence = 0, rtp = 0; uint64_t kept = 0; bool ready = false, hdr = false, full = false; };

class Scaler {
public:
  bool open(const StreamingDrawOpenV1 &o) {
    gpu = o.backend == STREAMING_DRAW_OPENGL ? openGl() : openVulkan(o);
    if (!gpu) { std::fprintf(stderr, "[scaler] could not set up the GPU, so it stays off\n"); return false; }
    live.load(o.base.settings);
    ten = (o.base.format & STREAMING_FORMAT_TEN_BIT) != 0;
    const bool full444 = (o.base.format & STREAMING_FORMAT_444) != 0;
    // H.264, HEVC and AV1 put chroma samples on the left, PyroWave in the middle.
    in = {o.base.width, o.base.height, ten, !full444 && !(o.base.format & 0xf0000)};
    const int w = int(in.width), h = int(in.height);
    sizes[0] = {w, h};
    sizes[1] = sizes[2] = full444 ? sizes[0] : PlaneSize{(w + 1) / 2, (h + 1) / 2};
    for (const PlaneSize &p : sizes) bytes += size_t(p.width) * size_t(p.height) * (ten ? 2 : 1);
    openGlStream = o.backend == STREAMING_DRAW_OPENGL;
    follow();
    hasLs1 = ls1Ready || ls1Installed();
    return true;
  }
  ~Scaler() { live.stop(); state = 0; }
  bool stale() const { return seen != live.version(); }

  // Called with each decoded frame, before Tsuki draws it. Never overwrites the frame
  // on screen, which Tsuki may ask for again, or one that still waits, if there is another.
  void keep(const uint8_t *yuv, size_t size, const StreamingFrameMeta &m) {
    if (size != bytes) return;
    const uint64_t onScreen = shown < 0 ? 0 : frames[shown].kept;
    const auto rank = [&](const Frame &f) { return f.kept && f.kept < onScreen ? 0 : f.kept ? 2 : 1; };
    size_t order[KeptFrames];
    for (size_t i = 0; i < KeptFrames; ++i) order[i] = i;
    std::sort(order, order + KeptFrames, [&](size_t a, size_t b) {
      const int x = rank(frames[a]), y = rank(frames[b]);
      return x != y ? x < y : frames[a].kept != frames[b].kept ? frames[a].kept < frames[b].kept : a < b;
    });
    for (size_t i : order) {
      if (int(i) == shown) continue;
      uint8_t *to = gpu->memory(i, bytes);
      if (!to) continue;
      std::memcpy(to, yuv, bytes);
      frames[i] = {m.tags[0], m.tags[1], ++count, true, m.tags[3] != 0, (m.tags[2] & 2) != 0};
      return;
    }
  }

  int32_t draw(const StreamingDrawFrameV1 &d) {
    if (stale()) follow();
    int which = -1;
    if (streaming_generated(d.frame)) which = shown; // Tsuki repeats the last picture
    else for (size_t i = 0; i < KeptFrames; ++i)
      if (frames[i].ready && frames[i].sequence == d.frame->tags[0] && frames[i].rtp == d.frame->tags[1] && (which < 0 || frames[i].kept > frames[which].kept)) which = int(i);
    if (which < 0) return 0;
    const Frame &f = frames[which];
    shown = which;
    // An HDR stream on an SDR screen needs Tsuki's tone mapping.
    if (f.hdr != (d.colour == STREAMING_COLOUR_PQ_BT2020)) return 0;

    const float *to = d.picture.destination;
    const Area area{int(std::lround(to[0] * float(d.width))), int(std::lround(to[1] * float(d.height))),
                    int(std::lround(to[2] * float(d.width))), int(std::lround(to[3] * float(d.height)))};
    if (area.w < 1 || area.h < 1) return 0;
    const Work work = choose(settings, in, area, f.hdr, ls1Ready);
    state = (work.larger ? SCALER_LARGER : 0) | (f.hdr ? SCALER_HDR : 0) | (hasLs1 ? SCALER_HAS_LS1 : 0);
    upscaling = work.up == Up::Fsr1 ? "FSR1" : work.up == Up::Mako ? "MAKO" : work.up == Up::Ls1 ? "LS1" : nullptr;
    note(d, area, work, f.hdr);
    if (work.nothing) return 0;
    if (!gpu->start(d)) return -1;
    const bool ok = draw(work, area, f, size_t(which));
    gpu->finish();
    return ok ? 1 : -1;
  }
  const char *upscaling = nullptr; // the upscaler in use, for the graphs

private:
  void follow() {
    seen = live.version();
    settings = Settings::read(live);
    if (settings.up != Up::Ls1) return;
    // Not finding LS1 is no reason to refuse the stream. Tsuki scales instead.
    const int variant = settings.ls1Sharpness / 25;
    if (variant == ls1Variant) return;
    Ls1Code code;
    ls1Ready = ls1Load(variant, openGlStream, code) && gpu->ls1(code);
    ls1Variant = variant;
  }
  bool draw(const Work &work, const Area &area, const Frame &f, size_t which) {
    const bool dither = settings.dithers(), hdr = f.hdr;
    // To what the surface can hold. Unlike on Windows, nothing says what the screen shows of that.
    const float levels = float((1 << std::min(gpu->bits(), ten ? 10 : 8)) - 1);
    if (dither) {
      if (!gpu->size(BlueNoisePicture, 64, 64, Kind::R32F, blueNoisePattern().data()) || !gpu->size(OrderedPicture, 8, 8, Kind::R32F, orderedPattern().data())) return false;
      gpu->pattern = settings.dither == Dither::Ordered ? OrderedPicture : BlueNoisePicture;
    }
    gpu->patterns = dither;
    const ConvertConstants c(in, hdr, f.full, levels);
    if (settings.temporal && (phase += PhaseStep) >= 1) phase -= 1;
    const DebandConstants deband(settings, c, hdr, frameIndex++);
    set(0, c); set(1, DitherConstants{phase}); set(2, CopyConstants{}); set(3, deband);
    if (!gpu->planes(which, sizes, ten)) return false;

    const Program convert = settings.deband ? P_convert_deband : P_convert, convertDither = settings.deband ? P_convert_deband_dither : P_convert_dither;
    if (work.up == Up::Off) return gpu->pass(dither ? convertDither : convert, Screen, area, {PlaneY, PlaneU, PlaneV});
    // Everything else starts from the whole frame as RGB, before any rounding.
    const int w = int(in.width), h = int(in.height);
    if (!gpu->size(Rgb, w, h, Kind::RGBA16) || !gpu->pass(convert, Rgb, {0, 0, w, h}, {PlaneY, PlaneU, PlaneV})) return false;
    if (work.up == Up::Fsr1) {
      if (!gpu->size(Middle, area.w, area.h, Kind::RGBA16)) return false;
      set(2, Fsr1Constants(in, area, settings.fsr1Sharpness, levels));
      return gpu->pass(hdr ? P_fsr1_easu_pq : P_fsr1_easu, Middle, {0, 0, area.w, area.h}, {Rgb}) &&
             gpu->pass(hdr ? dither ? P_fsr1_rcas_pq_dither : P_fsr1_rcas_pq : dither ? P_fsr1_rcas_dither : P_fsr1_rcas, Screen, area, {Middle});
    }
    if (work.up == Up::Mako) {
      set(2, MakoConstants(in, area, settings.makoSharpness, levels));
      return gpu->pass(dither ? P_mako_scaler_dither : P_mako_scaler, Screen, area, {Rgb});
    }
    const uint32_t size[12] = {in.width, in.height, in.width, in.height, 0, 0, 0, 0, uint32_t(area.w), uint32_t(area.h), 0, 0};
    set(Slots - 1, size); set(2, CopyConstants{{area.x, area.y}, levels});
    return gpu->size(First, w, h, Kind::RGBA8) && gpu->size(Second, w, h, Kind::RGBA8) && gpu->size(Feature, w * 2, h * 2, Kind::R8S) && gpu->size(Result, area.w, area.h, Kind::RGBA16F) &&
           gpu->stage(0, First, w, h, {Rgb}) && gpu->stage(1, Second, w, h, {First}) && gpu->stage(2, Feature, w, h, {Second}) && gpu->stage(3, Result, area.w, area.h, {Feature, Rgb}) &&
           gpu->pass(dither ? P_upscale_copy_dither : P_upscale_copy, Screen, area, {Result});
  }
  template <class T> void set(int slot, const T &value) { gpu->constants(slot, &value, sizeof(value)); }
  void note(const StreamingDrawFrameV1 &d, const Area &a, const Work &w, bool hdr) {
    const char *what = w.nothing ? "nothing to do" : upscaling ? upscaling : "effects only";
    if (said == what && saidWidth == a.w && saidHeight == a.h) return;
    said = what; saidWidth = a.w; saidHeight = a.h;
    std::fprintf(stderr, "[scaler] %ux%u to %dx%d in a %ux%u window: %s%s\n", in.width, in.height, a.w, a.h, d.width, d.height, what, hdr ? ", HDR" : "");
  }

  std::unique_ptr<Gpu> gpu;
  Settings settings;
  Stream in{};
  bool ten = false, openGlStream = false, ls1Ready = false, hasLs1 = false;
  int ls1Variant = -1;
  PlaneSize sizes[3]{};
  size_t bytes = 0; // of a frame
  Frame frames[KeptFrames];
  int shown = -1;
  uint64_t count = 0;
  uint32_t seen = 0, frameIndex = 0; // seen: which version of the settings this uses
  float phase = 0;
  const char *said = nullptr;
  int saidWidth = 0, saidHeight = 0;
};

Scaler *current; // the drawing half's, for the filter half

void *openDraw(const StreamingOpenV1 *info) {
  const auto *o = reinterpret_cast<const StreamingDrawOpenV1 *>(info);
  if (info->size < sizeof(*o) || !o->device || (o->backend != STREAMING_DRAW_OPENGL && o->backend != STREAMING_DRAW_VULKAN)) return nullptr;
  // In Tsuki's sandbox, this draws on the processor until the user picks a graphics card for
  // it, which takes a few frames a second at best. Tsuki then leaves out the other half too.
  if (o->base.flags & STREAMING_OPEN_ISOLATED && !(o->base.flags & STREAMING_DRAW_ACCELERATED)) {
    std::fprintf(stderr, "[scaler] off, because it has no graphics card in Tsuki's sandbox. Pick one on Tsuki's plugin page\n");
    return nullptr;
  }
  try {
    auto s = std::make_unique<Scaler>();
    if (s->open(*o)) return current = s.release();
  } catch (...) {}
  return nullptr;
}
void closeDraw(void *p) {
  if (current == p) current = nullptr;
  delete static_cast<Scaler *>(p);
}
int32_t effect(void *p, const StreamingDrawFrameV1 *frame) {
  try { return static_cast<Scaler *>(p)->draw(*frame); } catch (...) { return -1; }
}
int32_t filter(void *, uint8_t *yuv, size_t bytes, const StreamingFrameMeta *meta) {
  try { if (current) current->keep(yuv, bytes, *meta); } catch (...) {}
  return 0;
}
}

extern "C" STREAMING_MEDIA_EXPORT const StreamingMediaV1 *streaming_get_provider_v1(const char *contract) {
  static const StreamingMediaV1 filterTable = [] {
    StreamingMediaV1 t{};
    t.version = STREAMING_MEDIA_ABI; t.size = sizeof(t); t.id = "core.video-filter.xanderfrangos.scaler"; t.contract = "video-filter/1";
    t.open = [](const StreamingOpenV1 *) -> void * { return &current; }; t.close = [](void *) {}; t.filter = filter;
    return t;
  }();
  static const StreamingDrawMediaV1 drawTable = [] {
    StreamingDrawMediaV1 t{};
    t.base.version = STREAMING_MEDIA_ABI; t.base.size = sizeof(t); t.base.id = "core.video-draw.xanderfrangos.scaler"; t.base.contract = "video-draw/1";
    t.base.open = openDraw; t.base.close = closeDraw; t.effect = effect;
    t.redraw = [](void *p, uint64_t) -> int32_t { return static_cast<Scaler *>(p)->stale(); };
    return t;
  }();
  return !std::strcmp(contract, filterTable.contract) ? &filterTable : !std::strcmp(contract, drawTable.base.contract) ? &drawTable.base : nullptr;
}
TSUKI_LIVE(live)
TSUKI_EXPORT uint32_t tsuki_scaler_state_v1() { return state; }
// For the graphs plugin, on the presenter thread
TSUKI_EXPORT const char *tsuki_scaler_active_v1() { return current ? current->upscaling : nullptr; }
