// Four plugins in one library: several controllers at once, in the order of the
// Gamepad UI's Controllers page, and the two halves of the in-stream menu, which
// keeps button presses from the game while it is open. In Tsuki's sandbox, the fourth
// asks Tsuki for what the menu can't do there. That one has a thread of Tsuki's, and the
// menu's painting one of ours. Everything else runs on Tsuki's viewer thread.
#define SDL_MAIN_HANDLED
#define NOMINMAX
#ifdef _WIN32
#include <windows.h>
#endif
#include <SDL.h>
#include <cmath>
#include <cstdio>
#include <condition_variable>
#include <functional>
#include <thread>
#include "look.h"
#include "menu_card.h"
#include "overlay.h"
#include "source.h"

namespace {
int SDLCALL watch(void *, SDL_Event *e) {
  const Uint16 m = e->key.keysym.mod;
  if (e->type == SDL_KEYDOWN) menu.watch(uint32_t(e->key.keysym.scancode), m & KMOD_CTRL && m & KMOD_ALT && m & KMOD_SHIFT, e->key.repeat != 0);
  return 0;
}
const StreamingMapperV1 *keys() {
  static const StreamingMapperV1 table = [] {
    StreamingMapperV1 t{};
    t.base.version = STREAMING_MEDIA_ABI; t.base.size = sizeof(t);
    t.base.id = "core.desktop-input.xanderfrangos.moonlight-menu"; t.base.contract = "desktop-input/1";
    t.base.capabilities = STREAMING_EXTENDED_ROLE;
    t.base.open = [](const StreamingOpenV1 *) -> void * { menu.listening(true); SDL_AddEventWatch(watch, nullptr); return &menu; };
    t.base.close = [](void *) { SDL_DelEventWatch(watch, nullptr); menu.listening(false); };
    t.base.reset = [](void *) {};
    t.map = [](void *, const StreamingFocusedEventV1 *e, StreamingInputReportV1 *out, uint32_t capacity) -> int32_t { return menu.input(*e, out, capacity, SDL_GetTicks64()); };
    return t;
  }();
  return &table;
}

// What the menu needs from Tsuki in its sandbox. See viewer.h.
const StreamingSessionHooksV1 *requests() {
  static const StreamingSessionHooksV1 table = [] {
    StreamingSessionHooksV1 t{};
    t.base.version = STREAMING_MEDIA_ABI; t.base.size = sizeof(t);
    t.base.id = "core.session-hooks.xanderfrangos.moonlight-menu"; t.base.contract = "session-hooks/1";
    t.base.open = [](const StreamingOpenV1 *) -> void * { menu.asking(true); return &menu; };
    t.base.close = [](void *) { menu.asking(false); };
    t.poll = [](void *, uint64_t now, StreamingProposalV1 *p, uint8_t *out, uint32_t capacity) -> int32_t { return menu.poll(now, p, out, capacity); };
    t.result = [](void *, uint32_t tag, int32_t accepted, const uint8_t *data, size_t size) { menu.answered(tag, accepted != 0, data, size); };
    return t;
  }();
  return &table;
}

// Shows the menu. A thread of ours paints it, so the stream never waits.
class Card {
public:
  bool open(const StreamingOpenV1 *info) {
    const char *keys = streaming_setting(info->settings, "shortcut");
    ink.reset(new Ink(tvStyle(streaming_setting(info->settings, "style"))));
    overlay = overlay_open(info);
    if (!overlay || !ink->ok) return false;
    menu.tell([this] { { std::lock_guard<std::mutex> hold(lock); asked = true; } wake.notify_one(); });
    menu.drawing(true, shortcutNamed(keys));
    painter = std::thread([this] { work(); });
    return true;
  }
  ~Card() {
    menu.drawing(false);
    menu.tell(nullptr);
    { std::lock_guard<std::mutex> hold(lock); stopping = true; }
    wake.notify_one();
    if (painter.joinable()) painter.join();
    overlay_close(overlay);
  }
  int32_t draw(const StreamingDrawFrameV1 &f, StreamingLayerV1 &out) {
    const uint32_t opening = menu.opening(); // the menu's lock is never taken while ours is held
    const bool pointing = menu.pointing();
    std::unique_lock<std::mutex> hold(lock); // the painter only holds it to swap images
    if (int(f.width) != width || int(f.height) != height) { width = int(f.width); height = int(f.height); asked = true; wake.notify_one(); }
    const bool card = opening && front.kind == Menu::Shown::Card && front.opening == opening;
    const bool notice = !opening && front.kind == Menu::Shown::Notice && pointing;
    const bool was = out.area[2] > 0;
    showing = card || notice;
    out.flags = card ? STREAMING_LAYER_POINTER | STREAMING_LAYER_FOCUS : 0;
    if (!showing) { out.area[2] = out.area[3] = 0; return 0; }
    const Canvas &c = *front.canvas;
    const int x = card && !front.left ? (width - c.width) / 2 : card ? width / 32 : 0, y = card ? (height - c.height) / 2 : height - c.height;
    // The menu takes the whole window, so that no click gets past it.
    const float at[4] = {card ? 0 : float(x) / width, card ? 0 : std::max(0.0f, float(y) / height), card ? 1 : std::min(1.0f, float(c.width) / width), card ? 1 : std::min(1.0f, float(c.height) / height)};
    std::copy(at, at + 4, out.area);
    if (!fresh && !f.fresh && was) return 0;
    if (!overlay_upload(overlay, &f, c.pixels(), c.width, c.height)) return -1;
    overlay_draw_over(overlay, &f, x, y, card && !front.left ? DIM / 255.0f : 0);
    fresh = false;
    const MenuPlace place = front.place;
    hold.unlock();
    menu.placed(place, float(x), float(y), float(f.width), float(f.height));
    return 1;
  }
  bool stale() {
    const bool wanted = menu.opening() || menu.pointing();
    std::lock_guard<std::mutex> hold(lock);
    return fresh || wanted != showing;
  }

private:
  static constexpr uint8_t DIM = 0xa8;
  struct Image {
    std::unique_ptr<Canvas> canvas;
    Menu::Shown::Kind kind = Menu::Shown::Nothing;
    bool left = false;
    uint32_t opening = 0;
    MenuPlace place;
  };
  std::unique_ptr<Ink> ink; // before everything that draws with it
  Overlay *overlay = nullptr;
  std::thread painter;
  std::mutex lock;
  std::condition_variable wake;
  Image front;
  bool stopping = false, asked = false, fresh = false, showing = false;
  int width = 0, height = 0;

  void work() {
    MenuCard card(*ink);
    Image back;
    back.canvas.reset(new Canvas(*ink));
    std::unique_lock<std::mutex> hold(lock);
    front.canvas.reset(new Canvas(*ink));
    for (;;) {
      wake.wait(hold, [&] { return stopping || (asked && height); });
      if (stopping) break;
      asked = false;
      const int tall = height;
      hold.unlock();
      const Menu::Shown s = menu.look();
      back.kind = s.kind; back.left = s.left; back.opening = s.opening;
      const bool ok = s.kind == Menu::Shown::Card ? card.paint(*back.canvas, s.view, back.place, tall) : s.kind == Menu::Shown::Notice && card.notice(*back.canvas, s.title, s.text, tall);
      if (ok && s.kind == Menu::Shown::Card && !s.left) back.canvas->darken(DIM); // the rest of the window is darkened by the GPU
      hold.lock();
      if (!ok) back.kind = Menu::Shown::Nothing;
      std::swap(front, back);
      fresh = ok;
    }
    front.canvas.reset();
  }
};
const StreamingDrawMediaV1 *picture() {
  static const StreamingDrawMediaV1 table = [] {
    StreamingDrawMediaV1 t{};
    t.base.version = STREAMING_MEDIA_ABI; t.base.size = sizeof(t);
    t.base.id = "core.video-draw.xanderfrangos.moonlight-menu"; t.base.contract = "video-draw/1";
    t.base.open = [](const StreamingOpenV1 *info) -> void * {
      std::unique_ptr<Card> c(new Card);
      return c->open(info) ? c.release() : nullptr;
    };
    t.base.close = [](void *p) { delete static_cast<Card *>(p); };
    t.layer = [](void *p, const StreamingDrawFrameV1 *f, StreamingLayerV1 *out) -> int32_t { return static_cast<Card *>(p)->draw(*f, *out); };
    t.redraw = [](void *p, uint64_t) -> int32_t { return static_cast<Card *>(p)->stale(); };
    return t;
  }();
  return &table;
}
}

extern "C" STREAMING_MEDIA_EXPORT const StreamingMediaV1 *streaming_get_provider_v1(const char *contract) {
  if (!std::strcmp(contract, "controller-source/1")) return &source("core.controller-source.xanderfrangos.pads")->controller.base;
  if (!std::strcmp(contract, "desktop-input/1")) return &keys()->base;
  if (!std::strcmp(contract, "video-draw/1")) return &picture()->base;
  if (!std::strcmp(contract, "session-hooks/1")) return &requests()->base;
  return nullptr;
}
extern "C" STREAMING_MEDIA_EXPORT void streaming_pad_telemetry_v1(void *controllers, const StreamingPadSnapshotV1 *pads, uint32_t count) { self(controllers)->shared(pads, count); }
