// The fork's performance graphs. Three parts in one library: session-hooks/1
// collects numbers on Tsuki's stream worker, video-draw/1 shows the card, and
// desktop-input/1 can turn Tsuki's stats text off so that only the graphs show.
// A thread of ours paints, so a picture never waits for text.
#define SDL_MAIN_HANDLED
#ifdef _WIN32
#include <windows.h>
#endif
#include <SDL.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <thread>
#include "card.h"
#include "live.h"
#include "look.h"
#include "overlay.h"
#include "provider_extensions.h"
#include "stream_args.h"
#include "viewer.h"

namespace {
Feed feed; // shared by all parts
Viewer viewer; // only used on Tsuki's thread for session-hooks/1
LiveSettings live{"core.video-draw.xanderfrangos.graphs"};

// Follows whether Tsuki's stats show. Tsuki doesn't say, so this starts from the
// same command line and listens for the same shortcuts. With the Timestamp
// Pacing plugin installed it also corrects itself: Tsuki asks that for its
// stats text four times a second while they show. In the sandbox, Tsuki says it
// if the user lets us ask.
class StatsSwitch {
public:
  void open(bool only) {
    hold h(lock);
    graphsOnly = only;
    text = visible = StreamArgs::read().stats;
    changedMs = SDL_GetTicks64(); held = 0;
    if (!watching) SDL_AddEventWatch(watch, this);
    watching = true;
  }
  void close() { if (watching) SDL_DelEventWatch(watch, this); watching = false; hold h(lock); visible = false; }
  void only(bool on) { hold h(lock); if (graphsOnly && !on && visible != text) { flip = visible; } graphsOnly = on; }
  bool shown() { hold h(lock); return visible; }
  // Tsuki is about to switch its text.
  void toggled() {
    hold h(lock);
    text = !text; changedMs = SDL_GetTicks64();
    visible = graphsOnly ? !visible : text;
  }
  // For the menu. Returns whether Tsuki has to switch its text as well.
  bool toggle() {
    hold h(lock);
    if (graphsOnly) { visible = !visible; return false; }
    text = visible = !text; changedMs = SDL_GetTicks64();
    return true;
  }
  void check(bool really) { // from the presenter, whether the text shows
    hold h(lock);
    if (really == text || SDL_GetTicks64() - changedMs < 700) return;
    text = really;
    visible = !graphsOnly ? text : text ? !visible : visible;
  }
  // Whether to ask Tsuki to switch its text now
  bool wanted() {
    hold h(lock);
    if (!(graphsOnly && text) && !flip) return false;
    flip = false; text = !text; changedMs = SDL_GetTicks64();
    return true;
  }

private:
  using hold = std::lock_guard<std::mutex>;
  std::mutex lock;
  bool watching = false, graphsOnly = false, text = false, visible = false, flip = false;
  uint64_t changedMs = 0;
  uint32_t held = 0;
  static int SDLCALL watch(void *p, SDL_Event *e) {
    auto &s = *static_cast<StatsSwitch *>(p);
    if (e->type == SDL_KEYDOWN && !e->key.repeat && e->key.keysym.sym == SDLK_s && (e->key.keysym.mod & KMOD_CTRL) && (e->key.keysym.mod & KMOD_ALT) &&
        (e->key.keysym.mod & KMOD_SHIFT)) s.toggled();
    // Our Controllers plugin reports the buttons itself, after merging controllers.
    if ((e->type == SDL_CONTROLLERBUTTONDOWN || e->type == SDL_CONTROLLERBUTTONUP) && !pluginExport(PLUGIN_FILE("core.controller-source.xanderfrangos.pads"), "streaming_get_provider_v1")) {
      const uint32_t bit = e->cbutton.button == SDL_CONTROLLER_BUTTON_BACK ? 1 : e->cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER ? 2 :
                           e->cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER ? 4 : e->cbutton.button == SDL_CONTROLLER_BUTTON_X ? 8 : 0;
      const uint32_t was = s.held;
      s.held = e->type == SDL_CONTROLLERBUTTONDOWN ? was | bit : was & ~bit;
      if (s.held == 15 && was != 15) s.toggled();
    }
    return 0;
  }
} stats;

class Graphs {
public:
  bool open(const StreamingDrawOpenV1 &info) {
    live.load(info.base.settings);
    ink.reset(new Ink(tvStyle(live.text("style").c_str())));
    overlay = overlay_open(&info.base);
    if (!overlay || !ink->ok) return false;
    pacing = reinterpret_cast<TsukiTimestampStatsV2>(pluginExport(PLUGIN_FILE("core.vrr.xanderfrangos.timestamp"), "tsuki_timestamp_stats_v2"));
    upscaler = reinterpret_cast<const char *(*)()>(pluginExport(PLUGIN_FILE("core.video-draw.xanderfrangos.scaler"), "tsuki_scaler_active_v1"));
    stream.width = int(info.base.width); stream.height = int(info.base.height); stream.fps = int(info.base.fps); stream.format = info.base.format;
    stream.graphics = info.backend == STREAMING_DRAW_D3D11 ? L"D3D11" : info.backend == STREAMING_DRAW_VULKAN ? L"Vulkan" : L"OpenGL";
    const StreamArgs started = StreamArgs::read();
    stream.vsync = started.vsync && !started.unknown; stream.vrr = started.vrr;
    chosen.historySeconds = started.vrrHistory; chosen.toleranceUs = started.vrrTolerance;
    feed.mode(stream.vsync, stream.vrr, chosen);
    stats.open(live.text("shows") == "Graphs only");
    painter = std::thread([this] { work(); });
    return true;
  }
  ~Graphs() {
    { std::lock_guard<std::mutex> hold(lock); stopping = true; }
    wake.notify_one();
    if (painter.joinable()) painter.join();
    stats.close();
    overlay_close(overlay);
    live.stop();
  }
  int32_t draw(const StreamingDrawFrameV1 &f, StreamingLayerV1 &out) {
    TimestampStats *p = pacing ? pacing() : nullptr;
    if (p && !p->open) p = nullptr;
    if (f.frame) feed.drawing(f.id, *f.frame, f.now_us, p);
    if (p) stats.check(p->text_us && f.now_us < p->text_us + 450000);
    const bool show = stats.shown();
    std::lock_guard<std::mutex> hold(lock); // the painter only holds it to swap images
    width = int(f.width); height = int(f.height);
    if (p) {
      if (stream.vsync != !!p->vsync || stream.vrr != !!p->vrr) feed.mode(p->vsync, p->vrr, chosen); // what was asked for isn't always possible
      stream.vsync = p->vsync; stream.vrr = p->vrr; stream.timestamp = p->active;
    } else if (const Feed::Told t = feed.told(); t.known) {
      if (stream.vsync != t.vsync || stream.vrr != t.vrr) feed.mode(t.vsync, t.vrr, chosen);
      stream.vsync = t.vsync; stream.vrr = t.vrr; stream.timestamp = t.timestamp;
    }
    if (f.frame && !streaming_generated(f.frame)) stream.hdr = f.frame->tags[3] != 0;
    if (const char *name = upscaler ? upscaler() : nullptr) stream.upscaler = !std::strcmp(name, "MAKO") ? L"MAKO" : !std::strcmp(name, "LS1") ? L"LS1" : L"FSR"; else stream.upscaler = nullptr;
    if (!show || !ready) { out.area[2] = out.area[3] = 0; ready = ready && show; return 0; }
    const int x = left ? 0 : width - front->width; // the shadow's room keeps it off the edge
    out.area[0] = std::max(0.0f, float(x) / width); out.area[1] = 0;
    out.area[2] = std::min(1 - out.area[0], float(front->width) / width); out.area[3] = std::min(1.0f, float(front->height) / height);
    if (!changed && !f.fresh) return 0;
    const auto from = std::chrono::steady_clock::now();
    if (!overlay_upload(overlay, &f, front->pixels(), front->width, front->height)) return -1;
    if (changed) uploadMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - from).count();
    overlay_draw(overlay, &f, x, 0);
    changed = false;
    return 1;
  }
  bool stale() { const bool show = stats.shown(); std::lock_guard<std::mutex> hold(lock); return show && ready && changed; }

private:
  Overlay *overlay = nullptr;
  TsukiTimestampStatsV2 pacing = nullptr;
  const char *(*upscaler)() = nullptr;
  std::unique_ptr<Ink> ink; // before everything that draws with it
  std::thread painter;
  std::mutex lock;
  std::condition_variable wake;
  bool stopping = false, changed = false, ready = false, left = false;
  int width = 0, height = 0;
  float uploadMs = -1;
  StreamInfo stream;
  VrrTimingOptions chosen; // the history and tolerance of Tsuki's VRR settings
  std::unique_ptr<Canvas> front;

  void read(Look &look, float &size) {
    look = Look();
    look.visible = 0;
    for (const GraphSpec &g : GRAPHS) if (live.on(g.key, false)) look.visible |= 1u << g.id;
    look.chips = live.on("chips", true);
    const int plots[] = {28, 40, 64};
    look.plot = plots[live.pick("height", {"Compact", "Normal", "Tall"}, 1)];
    look.opacity = float(live.number("opacity", 75)) / 100; // "75%"
    look.seconds = std::clamp(live.number("history", 10), 1, 60); // "10 seconds"
    size = float(live.number("size", 0)) / 100; // "Automatic" is 0
    stats.only(live.text("shows") == "Graphs only");
    std::lock_guard<std::mutex> hold(lock);
    left = live.text("position") == "Left";
  }
  void work() {
    using Clock = std::chrono::steady_clock;
    Card card(*ink);
    std::unique_ptr<Canvas> back(new Canvas(*ink));
    { std::lock_guard<std::mutex> hold(lock); front.reset(new Canvas(*ink)); }
    std::deque<Point> points;
    Cost painting, uploading;
    Look look;
    float size = 1;
    uint32_t settings = 0;
    auto before = Clock::now(), due = before;
    bool wasVisible = false;
    for (unsigned tick = 0;; ++tick) {
      due = std::max(due + std::chrono::milliseconds(100), Clock::now() - std::chrono::milliseconds(300)); // a long stall is not made up for
      int w, h;
      StreamInfo info;
      {
        std::unique_lock<std::mutex> hold(lock);
        if (wake.wait_until(hold, due, [&] { return stopping; })) break;
        w = width; h = height; info = stream;
        if (uploadMs >= 0 && wasVisible) uploading.add(uploadMs, size_t(look.seconds) * 5);
        uploadMs = -1;
      }
      if (settings != live.version()) { settings = live.version(); read(look, size); }
      if (tick % 10 == 0) feed.audio.open(AudioStatsMap::self(), false); // sound may start later, or never
      const auto now = Clock::now();
      points.push_back(feed.take(std::chrono::duration<double>(now - before).count()));
      before = now;
      while (points.size() > size_t(look.seconds) * 10) points.pop_front();
      // They cover a full window when they appear, so counting never stops.
      const bool show = stats.shown();
      if (show && !wasVisible) { painting.values.clear(); uploading.values.clear(); }
      if (show && h > 0 && (tick % 2 == 0 || !wasVisible)) {
        const float scale = size > 0 ? size : std::clamp(h / 1080.0f, 0.75f, 3.0f);
        const auto from = Clock::now();
        const bool painted = card.paint(*back, points, look, info, painting, uploading, scale, w, h);
        painting.add(std::chrono::duration<float, std::milli>(Clock::now() - from).count(), size_t(look.seconds) * 5);
        std::lock_guard<std::mutex> hold(lock);
        if (painted) { std::swap(front, back); changed = true; }
        ready = painted;
      }
      wasVisible = show;
    }
    std::lock_guard<std::mutex> hold(lock);
    ready = false;
    front.reset();
  }
};

Graphs *self(void *p) { return static_cast<Graphs *>(p); }
void *openGraphs(const StreamingOpenV1 *info) {
  if (info->size < sizeof(StreamingDrawOpenV1)) return nullptr;
  try { std::unique_ptr<Graphs> c(new Graphs); if (c->open(*reinterpret_cast<const StreamingDrawOpenV1 *>(info))) return c.release(); } catch (...) {}
  return nullptr;
}
}
TSUKI_LIVE(live)

// For our Controllers plugin and its menu. The first is for when Tsuki is about to
// switch its stats text. The second switches the graphs, and returns 1 if Tsuki's
// text has to be switched with them.
TSUKI_EXPORT void tsuki_graphs_stats_toggled_v1() { stats.toggled(); }
TSUKI_EXPORT int tsuki_graphs_toggle_v1() { return stats.toggle(); }

extern "C" STREAMING_MEDIA_EXPORT const StreamingMediaV1 *streaming_get_provider_v1(const char *contract) {
  static const StreamingDrawMediaV1 draw = [] {
    StreamingDrawMediaV1 t{};
    t.base.version = STREAMING_MEDIA_ABI; t.base.size = sizeof(t);
    t.base.id = "core.video-draw.xanderfrangos.graphs"; t.base.contract = "video-draw/1";
    t.base.open = openGraphs;
    t.base.close = [](void *p) { delete self(p); };
    t.layer = [](void *p, const StreamingDrawFrameV1 *f, StreamingLayerV1 *out) -> int32_t { return self(p)->draw(*f, *out); };
    t.redraw = [](void *p, uint64_t) -> int32_t { return self(p)->stale(); };
    return t;
  }();
  static const StreamingSessionHooksExV1 hooks = [] {
    StreamingSessionHooksExV1 t{};
    StreamingMediaV1 &base = t.hooks.base;
    base.version = STREAMING_MEDIA_ABI; base.size = sizeof(t);
    base.id = "core.session-hooks.xanderfrangos.graphs"; base.contract = "session-hooks/1";
    base.capabilities = STREAMING_EXTENDED_FACTS;
    base.open = [](const StreamingOpenV1 *) -> void * { feed.start(); viewer.restart(); return &feed; };
    base.close = [](void *) { feed.stop(); };
    t.hooks.arrival = [](void *, const StreamingArrivalV1 *a, const uint8_t *) { feed.arrival(*a); };
    t.hooks.decoded = [](void *, const StreamingDecodedV1 *d) { feed.decode(*d); };
    t.hooks.presentation = [](void *, const StreamingPresentationV1 *p) { feed.presentation(*p); };
    t.hooks.clock = [](void *, const StreamingAudioClockV1 *c) { feed.sound(*c); };
    t.hooks.gap = [](void *, uint64_t missed) { if (missed) feed.gap(); };
    // Asking to be polled is also what makes Tsuki send the totals.
    t.hooks.poll = [](void *, uint64_t now, StreamingProposalV1 *p, uint8_t *out, uint32_t capacity) -> int32_t { return viewer.poll(now, p, out, capacity); };
    t.hooks.result = [](void *, uint32_t tag, int32_t accepted, const uint8_t *data, size_t size) {
      const Json reply = viewer.result(tag, accepted != 0, data, size);
      if (!reply) return;
      feed.tell(reply);
      stats.check(viewer.visible);
    };
    t.counters = [](void *, const StreamingCountersV1 *c) { feed.counters(*c); };
    return t;
  }();
  static const StreamingMapperV1 input = [] {
    StreamingMapperV1 t{};
    t.base.version = STREAMING_MEDIA_ABI; t.base.size = sizeof(t);
    t.base.id = "core.desktop-input.xanderfrangos.graphs"; t.base.contract = "desktop-input/1";
    t.base.capabilities = STREAMING_EXTENDED_ROLE;
    t.base.open = [](const StreamingOpenV1 *) -> void * { return &stats; };
    t.base.close = [](void *) {};
    t.base.reset = [](void *) {};
    t.map = [](void *, const StreamingFocusedEventV1 *e, StreamingInputReportV1 *out, uint32_t capacity) -> int32_t {
      if (e->base.kind != STREAMING_FOCUSED_POLL) return STREAMING_DESKTOP_DEFAULT;
      if (!capacity || !stats.wanted()) return 0;
      *out = StreamingInputReportV1{};
      out->base.kind = STREAMING_LOCAL_ACTION; out->base.x = STREAMING_LOCAL_STATS;
      return 1;
    };
    return t;
  }();
  if (!std::strcmp(contract, "video-draw/1")) return &draw.base;
  if (!std::strcmp(contract, "session-hooks/1")) return &hooks.hooks.base;
  if (!std::strcmp(contract, "desktop-input/1")) return &input.base;
  return nullptr;
}
