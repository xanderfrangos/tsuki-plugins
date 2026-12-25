// Timestamp Pacing on Linux, made for SteamOS. Tsuki only starts its pacing
// plugins under Wayland, and Steam's Game Mode runs games under X11. It does ask
// one part there when to show each frame, on both of its ways to draw: the one
// for FSR Frame Smoothing. So this takes that part's place, returns every frame
// as it is, and only answers with a time.
//
// With Timestamp Pacing turned off, Tsuki gets its own FSR part back, untouched.
//
// The rules for Gamescope are the fork's. What it learned on a Steam Deck and a
// Steam Machine is in its docs/gamescope-timestamp-pacing-testing.md.
#include <dlfcn.h>
#include <unistd.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <string>
#include "repair_provider.h"
#ifdef TEST_DISPLAY // the test brings a made-up one
#include TEST_DISPLAY
#else
#include "display_linux.h"
#endif
#include "file_settings.h"
#include "pacer.h"
#include "settings.h"
#include "stream_args.h"

namespace {
constexpr const char *Id = "core.video-repair.fsr3", *Tag = "[timestamp]";
constexpr uint64_t FurthestUs = 25000; // Tsuki ignores a later time
constexpr uint64_t LogEveryUs = 5000000;
constexpr uint64_t GamescopeLatchUs = 4000; // measured by the fork on a Steam Deck

TimestampStats published;
LiveSettings live{"core.vrr.xanderfrangos.timestamp"};

struct Stream {
  enum Mode { Unknown, Fixed, Limited, Adaptive, Tearing };
  static const char *name(Mode m) {
    const char *const names[] = {"unknown", "a fixed refresh rate", "Steam's frame limit", "VRR", "tearing allowed"};
    return names[m];
  }
  TimestampPacingOptions options;
  Pacer pacer;
  Gamescope gamescope;
  Screen screen;
  Mode mode = Unknown;
  bool inGamescope = false, vsync = true, theirs = false;
  const bool vulkan;
  uint32_t settings;
  uint64_t countedFromUs = 0, countedFrom = 0; // refreshes, outside Gamescope
  // The frame before this one: what Tsuki was asked for, and what it did
  uint64_t askedUs = 0, askedLeadUs = 0, handoffUs = 0, lastId = 0, lastStartUs = 0, lastDecodedUs = 0;
  uint64_t logAtUs = 0;

  explicit Stream(const M7OpenV1 &info, bool vulkan)
      : options(choose()), pacer(options, std::max<int>(1, int(info.fps)), 1e6 / 60, true, FurthestUs), vulkan(vulkan), settings(live.version()) {
    const StreamArgs args = StreamArgs::read();
    vsync = args.vsync;
    // Tsuki uses its own pacing under Wayland, which gets to see the display
    if (const auto driver = reinterpret_cast<const char *(*)()>(dlsym(RTLD_DEFAULT, "SDL_GetCurrentVideoDriver"))) {
      const char *at = driver();
      theirs = at && !std::strcmp(at, "wayland");
    }
    if (!theirs && Gamescope::running() && !(inGamescope = gamescope.open()))
      std::fprintf(stderr, "%s Gamescope's settings can't be read\n", Tag);
    // Tsuki measures drawing with Vulkan. With OpenGL this is a guess.
    pacer.drawUs = vulkan ? 1000 : 1500;
    pacer.hurries = true;
    pacer.reset();
    published = {};
    published.size = sizeof published;
    published.open = 1; published.vsync = vsync;
    published.active = published.possible = !theirs;
    if (theirs) std::fprintf(stderr, "%s this window uses Wayland, so Tsuki's own pacing is used\n", Tag);
    else std::fprintf(stderr, "%s pacing %u FPS by the host's timestamps, V-Sync %s\n", Tag, unsigned(pacer.fps), vsync ? "on" : "off");
  }
  ~Stream() { published = {}; }

  // Gamescope draws its picture some milliseconds before the refresh. A frame
  // that comes later than that has to wait for the next one.
  static TimestampPacingOptions choose() {
    TimestampPacingOptions o = timestampOptions(live);
    if (Gamescope::running() && o.vsyncMarginUs == TimestampPacingOptions().vsyncMarginUs) o.vsyncMarginUs = TimestampPacingOptions::GamescopeVsyncMarginUs;
    return o;
  }
  void reset() { pacer.reset(); askedUs = handoffUs = countedFromUs = 0; mode = Unknown; }

  void watch(uint64_t nowUs, uint32_t refreshUs) {
    const Gamescope::State g = inGamescope ? gamescope.read(nowUs) : Gamescope::State();
    const Screen::Refresh r = screen.last(nowUs, g.refreshHz ? g.refreshHz : refreshUs ? uint32_t(std::lround(1e6 / refreshUs)) : 0);
    double periodUs = screen.periodUs();
    if (periodUs <= 0) periodUs = g.refreshHz ? 1e6 / g.refreshHz : refreshUs ? refreshUs : pacer.refreshUs;
    // VRR comes first: a frame limit then only spaces the frames, and there are
    // no fixed refreshes to line up with. The limit beats tearing.
    const Mode now = !g.valid ? Fixed : g.vrr ? Adaptive : g.limited ? Limited : g.tearing ? Tearing : Fixed;
    // Gamescope shows frames at refreshes even without V-Sync here
    const bool loose = (!vsync && !g.valid) || now == Adaptive || now == Tearing;
    if (now != mode || std::fabs(periodUs - pacer.refreshUs) > 1) {
      mode = now;
      pacer.refreshUs = periodUs;
      pacer.follows = loose;
      pacer.latchUs = g.valid ? GamescopeLatchUs : 0;
      // With V-Sync every frame waits for a refresh of its own. Without it, the
      // newest one wins. PyroWave always gets V-Sync from Gamescope.
      pacer.replaces = g.valid && !vsync && !vulkan && now == Fixed;
      pacer.startGrid();
      countedFromUs = 0;
      published.vrr = now == Adaptive;
      std::fprintf(stderr, "%s %s at %.2f Hz: frames are shown %s\n", Tag, name(mode), 1e6 / periodUs, loose ? "at their own times" : r.valid ? "on the screen's refreshes" : "at their own times, since the refreshes can't be read");
    }
    if (!r.valid || loose) return;
    // Outside Gamescope nothing says whether the screen follows the frames. If
    // it does, it refreshes less often than its settings say.
    if (!g.valid && (!countedFromUs || r.atUs > countedFromUs + 500000)) {
      const double measuredUs = r.number > countedFrom ? double(r.atUs - countedFromUs) / double(r.number - countedFrom) : 0;
      const bool follows = countedFromUs && measuredUs > pacer.refreshUs * 1.02;
      if (follows != pacer.follows) {
        pacer.follows = follows;
        pacer.startGrid();
        std::fprintf(stderr, "%s the screen %s\n", Tag, follows ? "follows the frames (VRR)" : "has a fixed refresh rate");
      }
      countedFromUs = r.atUs; countedFrom = r.number;
    }
    if (!pacer.follows) pacer.grid.observe(r.atUs);
  }

  // The frame before this one has been handed over
  void settle(uint64_t handoff) {
    if (!handoff || handoff == handoffUs) return;
    handoffUs = handoff;
    // Tsuki reports the time it was asked for unless it was later than that
    const uint64_t submittedUs = askedUs && handoff == askedUs ? askedUs - askedLeadUs : handoff;
    pacer.commit(lastId);
    TimestampFrame &f = pacer.next;
    f.id = lastId; f.submitted_us = submittedUs;
    if (f.flags & TS_PLANNED) f.error_us = int32_t(int64_t(submittedUs) - int64_t(pacer.plannedUs));
    published.recent[published.count % 64] = f;
    published.queue_us[published.count % 64] = uint32_t(std::min<uint64_t>(submittedUs > lastDecodedUs + f.drawing_us ? submittedUs - lastDecodedUs - f.drawing_us : 0, 1000000));
    ++published.count;
  }

  int32_t frame(const M7RepairFrameV1 &r) {
    if (theirs || r.size < sizeof(M7RepairFrameV1) || !r.schedule || !r.frame) return 0;
    if (settings != live.version()) { settings = live.version(); options = choose(); reset(); }
    const M7GpuRepairFrameV1 *gpu = r.size >= sizeof(M7GpuRepairFrameV1) ? reinterpret_cast<const M7GpuRepairFrameV1 *>(&r) : nullptr;
    M7RepairScheduleV1 &out = *r.schedule;
    const uint64_t nowUs = r.now_us, decodedUs = out.decoded_us ? out.decoded_us : nowUs;
    settle(gpu ? gpu->handoff_us : r.previous_target_us);
    watch(nowUs, out.refresh_us);
    const uint64_t drawnUs = gpu ? gpu->gpu_decode_us + gpu->gpu_draw_us : 0;
    if (drawnUs) pacer.drew(drawnUs);
    pacer.next = {};
    pacer.next.rtp = m7_generated(r.frame) ? 0 : r.frame->tags[1];
    pacer.next.drawing_us = uint32_t(std::min<uint64_t>(drawnUs, 1000000));
    lastId = r.id; lastStartUs = nowUs; lastDecodedUs = decodedUs;
    // Tsuki hands a frame over this long before the time it is given
    const uint64_t leadUs = std::min<uint32_t>(out.refresh_us / 5, 1600);
    pacer.maximumHoldUs = FurthestUs - leadUs;
    const uint64_t ours = pacer.plan(*r.frame, decodedUs, nowUs, gpu ? gpu->overlap_us : 0);
    log(nowUs);
    askedUs = 0;
    if (ours <= nowUs) return 0;
    pacer.next.flags |= TS_PLANNED;
    pacer.plannedUs = ours;
    askedUs = ours + leadUs; askedLeadUs = leadUs;
    out.source_period_us = uint32_t(std::clamp(pacer.timing.sourcePeriodUs(), 1000., 1000000.));
    out.target_us = askedUs;
    return 0; // the frame itself stays as it is
  }

  void log(uint64_t nowUs) {
    if (!logAtUs) logAtUs = nowUs + LogEveryUs;
    if (nowUs < logAtUs || !pacer.frames) return;
    logAtUs = nowUs + LogEveryUs;
    std::fprintf(stderr, "%s %.1f FPS source, buffer %.1f ms, late %.1f%%, repeats %u, drawing %.1f ms, %s, %s\n", Tag,
                 1e6 / pacer.timing.sourcePeriodUs(), pacer.timing.bufferUs() / 1000, 100. * pacer.late / pacer.frames, pacer.repeats, pacer.drawUs / 1000.,
                 name(mode), pacer.follows ? "at their own times" : pacer.grid.valid(nowUs) ? "on the refresh grid" : "no refresh grid");
    pacer.frames = pacer.late = pacer.repeats = pacer.missed = 0;
  }
};

void *open(const M7OpenV1 *info) {
  try { return new Stream(*info, (info->flags & M7_REPAIR_VULKAN_FSR) != 0); }
  catch (...) { return nullptr; }
}

// Tsuki's own part, from its package
const M7MediaV1 *fsr() {
  char self[4096];
  const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
  std::string path(self, n > 0 ? size_t(n) : 0);
  path.erase(path.rfind('/') == std::string::npos ? 0 : path.rfind('/'));
  void *lib = dlopen((path + "/core-plugins/" + Id + ".so").c_str(), RTLD_NOW | RTLD_LOCAL);
  const auto get = lib ? reinterpret_cast<const M7MediaV1 *(*)()>(dlsym(lib, "m7_get_media_v1")) : nullptr;
  const M7MediaV1 *table = get ? get() : nullptr;
  if (!table) { const char *why = dlerror(); std::fprintf(stderr, "%s Tsuki's FSR Frame Smoothing can't be loaded: %s\n", Tag, why ? why : "it is empty"); }
  return table;
}
}
TSUKI_LIVE(live)

TSUKI_EXPORT const M7MediaV1 *m7_get_media_v1() {
  static const M7RepairMediaV1 ours = [] {
    M7RepairMediaV1 t{};
    t.base.version = M7_MEDIA_ABI; t.base.size = sizeof t;
    t.base.id = Id; t.base.contract = "video-repair/1";
    // Says it can work beside the Vulkan drawing. It never asks for a changed frame.
    t.base.capabilities = M7_REPAIR_VULKAN_FSR;
    t.base.open = open;
    t.base.close = [](void *p) { delete static_cast<Stream *>(p); };
    t.base.reset = [](void *p) { static_cast<Stream *>(p)->reset(); };
    t.repair = [](void *p, const M7RepairFrameV1 *r, uint32_t *) -> int32_t { return static_cast<Stream *>(p)->frame(*r); };
    return t;
  }();
  static const M7MediaV1 *const chosen = [] {
    live.load(FileSettings(live.table.id).get());
    if (live.on("pacing", false)) return &ours.base;
    const M7MediaV1 *table = fsr();
    return table ? table : &ours.base;
  }();
  return chosen;
}
// For the other plugins. Use it on the presenter thread.
TSUKI_EXPORT TimestampStats *tsuki_timestamp_stats_v2() { return &published; }
