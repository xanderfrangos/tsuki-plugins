// Graphs over the stream for what Tsuki doesn't show. Two halves in one library:
// session-hooks/1 collects numbers on Tsuki's stream worker, video-draw/1 shows
// the card. A thread of ours paints it, so a picture never waits for text.
#include <windows.h>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <thread>
#include "graphs.h"
#include "overlay.h"

namespace {
Feed feed; // shared by both halves
std::atomic<int> visible{1};

class Card {
public:
  bool open(const M7OpenV1 &info) {
    for (int i = 0; i < GRAPH_COUNT; ++i) if (on(info, GRAPHS[i].key, true)) look.visible |= 1u << i;
    pacing = reinterpret_cast<const TimestampStats *(*)()>(reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"core.vrr.xanderfrangos.timestamp.dll"), "tsuki_timestamp_stats_v1")));
    if (!pacing) look.visible &= ~(1u << (GRAPH_COUNT - 1)); // nothing to show without that plugin
    look.opacity = number(info, "opacity", 75) / 100.0f;
    look.points = number(info, "seconds", 10) * 10;
    size = number(info, "size", 100) / 100.0f;
    const char *at = m7_setting(info.settings, "position");
    right = !at || std::strstr(at, "right"); low = at && std::strstr(at, "Bottom");
    visible = on(info, "start_shown", true);
    overlay = overlay_open(&info);
    if (!overlay) return false;
    painter = std::thread([this] { work(); });
    return true;
  }
  ~Card() {
    { std::lock_guard<std::mutex> hold(lock); stopping = true; }
    wake.notify_one();
    if (painter.joinable()) painter.join();
    overlay_close(overlay);
  }
  int32_t draw(const M7DrawFrameV1 &f, M7LayerV1 &out) {
    if (f.frame) feed.shown(*f.frame, pacing ? pacing() : nullptr);
    std::lock_guard<std::mutex> hold(lock); // the painter only holds it to swap images
    width = int(f.width); height = int(f.height);
    if (!visible || !image) { out.area[2] = out.area[3] = 0; return 0; }
    const int margin = int(16 * image->scale);
    const int x = right ? width - image->width - margin : margin, y = low ? height - image->height - margin : margin;
    out.area[0] = float(x) / width; out.area[1] = float(y) / height;
    out.area[2] = float(image->width) / width; out.area[3] = float(image->height) / height;
    if (!changed && !f.fresh) return 0;
    if (!overlay_upload(overlay, &f, image->pixels(), image->width, image->height)) return -1;
    overlay_draw(overlay, &f, x, y);
    changed = false;
    return 1;
  }
  bool stale() { std::lock_guard<std::mutex> hold(lock); return visible && changed; }

private:
  Overlay *overlay = nullptr;
  const TimestampStats *(*pacing)() = nullptr;
  Look look;
  float size = 1;
  bool right = true, low = false;
  std::thread painter;
  std::mutex lock;
  std::condition_variable wake;
  bool stopping = false, changed = false;
  int width = 0, height = 0;
  std::unique_ptr<Canvas> image;
  Gdi gdi; // before the images, after which it has to go

  static bool on(const M7OpenV1 &info, const char *key, bool otherwise) { const char *v = m7_setting(info.settings, key); return v ? !std::strcmp(v, "true") : otherwise; }
  static int number(const M7OpenV1 &info, const char *key, int otherwise) { const char *v = m7_setting(info.settings, key); return v ? std::atoi(v) : otherwise; }

  void work() {
    using Clock = std::chrono::steady_clock;
    std::deque<Point> points;
    auto before = Clock::now(), due = before;
    bool wasVisible = false;
    for (int tick = 0;; ++tick) {
      due = std::max(due + std::chrono::milliseconds(100), Clock::now()); // a stall is not made up for
      int w, h;
      {
        std::unique_lock<std::mutex> hold(lock);
        if (wake.wait_until(hold, due, [&] { return stopping; })) break;
        w = width; h = height;
      }
      const auto now = Clock::now();
      points.push_back(feed.take(std::chrono::duration<double>(now - before).count()));
      before = now;
      while (points.size() > size_t(look.points)) points.pop_front();
      const bool show = visible;
      if (show && h && (tick % 2 == 0 || !wasVisible)) {
        const float scale = std::clamp(h / 1080.0f, 0.75f, 3.0f) * size;
        auto next = paint(points, look, scale, w - int(32 * scale), h - int(32 * scale));
        if (next) next->pixels();
        std::lock_guard<std::mutex> hold(lock);
        std::swap(image, next);
        changed = true;
      }
      wasVisible = show;
    }
    std::lock_guard<std::mutex> hold(lock);
    image.reset();
  }
};

Card *card(void *p) { return static_cast<Card *>(p); }
void *openCard(const M7OpenV1 *info) {
  try { std::unique_ptr<Card> c(new Card); if (c->open(*info)) return c.release(); } catch (...) {}
  return nullptr;
}
}

// For the in-stream menu: 0 hides the graphs, 1 shows them, -1 only asks.
extern "C" __declspec(dllexport) int tsuki_graphs_show_v1(int show) {
  if (show >= 0) visible = show != 0;
  return visible;
}

extern "C" M7_MEDIA_EXPORT const M7MediaV1 *m7_get_provider_v1(const char *contract) {
  static const M7DrawMediaV1 draw = [] {
    M7DrawMediaV1 t{};
    t.base.version = M7_MEDIA_ABI; t.base.size = sizeof(t);
    t.base.id = "core.video-draw.xanderfrangos.graphs"; t.base.contract = "video-draw/1";
    t.base.open = openCard;
    t.base.close = [](void *p) { delete card(p); };
    t.layer = [](void *p, const M7DrawFrameV1 *f, M7LayerV1 *out) -> int32_t { return card(p)->draw(*f, *out); };
    t.redraw = [](void *p, uint64_t) -> int32_t { return card(p)->stale(); };
    return t;
  }();
  static const M7SessionHooksExV1 hooks = [] {
    M7SessionHooksExV1 t{};
    M7MediaV1 &base = t.hooks.base;
    base.version = M7_MEDIA_ABI; base.size = sizeof(t);
    base.id = "core.session-hooks.xanderfrangos.graphs"; base.contract = "session-hooks/1";
    base.capabilities = M7_EXTENDED_FACTS;
    base.open = [](const M7OpenV1 *) -> void * { feed.start(); return &feed; };
    base.close = [](void *) { feed.stop(); };
    t.hooks.arrival = [](void *, const M7ArrivalV1 *a, const uint8_t *) { feed.arrival(*a); };
    t.hooks.decoded = [](void *, const M7DecodedV1 *d) { feed.decode(*d); };
    t.hooks.clock = [](void *, const M7AudioClockV1 *c) { feed.clock(*c); };
    t.hooks.gap = [](void *, uint64_t missed) { if (missed) feed.gap(); };
    // Asking to be polled is what makes Tsuki send the totals.
    t.hooks.poll = [](void *, uint64_t, M7ProposalV1 *, uint8_t *, uint32_t) -> int32_t { return M7_HOOK_IDLE; };
    t.hooks.result = [](void *, uint32_t, int32_t, const uint8_t *, size_t) {};
    t.counters = [](void *, const M7CountersV1 *c) { feed.counters(*c); };
    return t;
  }();
  if (!std::strcmp(contract, "video-draw/1")) return &draw.base;
  if (!std::strcmp(contract, "session-hooks/1")) return &hooks.hooks.base;
  return nullptr;
}
