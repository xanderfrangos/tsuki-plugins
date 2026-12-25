// Three plugins in one library: several controllers at once with the Steam
// Controller (2026), and the two halves of the in-stream menu, which keeps
// button presses from the game while it is open. Everything runs on Tsuki's
// viewer thread, except the Steam Controller driver's reading.
#define SDL_MAIN_HANDLED
#define NOMINMAX
#include <windows.h>
#include <SDL.h>
#include <cmath>
#include <cstdio>
#include <functional>
#include "controllers.h"
#include "overlay.h"

namespace {
Menu menu; // shared by all three

Controllers *self(void *p) { return static_cast<Controllers *>(p); }

void *open(const M7OpenV1 *info) {
  try {
    std::unique_ptr<Controllers> c(new Controllers(menu));
    if (c->open(info->settings)) return c.release();
    std::fprintf(stderr, "[controllers] SDL could not start: %s\n", SDL_GetError());
  } catch (...) {}
  return nullptr;
}

// An error from any of these ends the stream, so they never report one.
const M7PadSourceV2 *source() {
  static const M7PadSourceV2 table = [] {
    M7PadSourceV2 t{};
    M7MediaV1 &base = t.controller.base;
    base.version = M7_MEDIA_ABI; base.size = sizeof(t);
    base.id = "core.controller-source.xanderfrangos.pads"; base.contract = "controller-source/1";
    base.capabilities = M7_ROLE_V2 | M7_CONTROLLER_BATTERY;
    base.open = open;
    base.close = [](void *p) { delete self(p); };
    base.controllers = [](void *p, M7ControllerV1 *out, uint32_t capacity) -> int32_t { return self(p)->poll(out, int(capacity)); };
    t.controller.battery = [](void *p, uint8_t *state, uint8_t *percent) -> int32_t { return self(p)->battery(0, *state, *percent); };
    t.details = [](void *p, M7PadDetailsV2 *out) -> int32_t { return self(p)->details(*out); };
    t.feedback = [](void *p, const M7FeedbackV1 *f) { self(p)->feedback(*f); };
    t.surface = [](void *p, uint8_t index, M7SurfaceV1 *out) -> int32_t { return index == 1 && self(p)->surface(*out); };
    t.attached = [](void *p, uint8_t index) -> int32_t { return self(p)->attached(index); };
    t.battery_at = [](void *p, uint8_t index, uint8_t *state, uint8_t *percent) -> int32_t { return self(p)->battery(index, *state, *percent); };
    t.attributes = [](void *p, uint8_t index, uint8_t *out, uint32_t capacity) -> int32_t { return index ? 0 : self(p)->attributes(out, capacity); };
    return t;
  }();
  return &table;
}

const M7MapperV1 *keys() {
  static const M7MapperV1 table = [] {
    M7MapperV1 t{};
    t.base.version = M7_MEDIA_ABI; t.base.size = sizeof(t);
    t.base.id = "core.desktop-input.xanderfrangos.moonlight-menu"; t.base.contract = "desktop-input/1";
    t.base.capabilities = M7_EXTENDED_ROLE;
    t.base.open = [](const M7OpenV1 *) -> void * { menu.listening(true); return &menu; };
    t.base.close = [](void *) { menu.listening(false); };
    t.base.reset = [](void *) {};
    t.map = [](void *, const M7FocusedEventV1 *e, M7InputReportV1 *out, uint32_t capacity) -> int32_t { return menu.input(*e, out, capacity, SDL_GetTicks64()); };
    return t;
  }();
  return &table;
}

struct Card {
  Gdi gdi;
  Overlay *overlay = nullptr;
  ~Card() { menu.drawing(false); overlay_close(overlay); }
  int32_t draw(const M7DrawFrameV1 &f, M7LayerV1 &out) {
    out.flags = M7_LAYER_POINTER | M7_LAYER_FOCUS;
    if (!menu.isOpen() || !f.height) { menu.take(false); out.area[2] = out.area[3] = 0; return 0; }
    if (!menu.take(f.fresh || out.area[2] <= 0)) return 0;
    const auto c = menu.paint(std::clamp(f.height / 1080.0f, 0.75f, 3.0f), int(f.height));
    const int x = (int(f.width) - c->width) / 2, y = (int(f.height) - c->height) / 2;
    if (!overlay_upload(overlay, &f, c->pixels(), c->width, c->height)) return -1;
    overlay_draw(overlay, &f, x, y);
    out.area[0] = std::max(0.0f, float(x) / f.width); out.area[1] = std::max(0.0f, float(y) / f.height);
    out.area[2] = std::min(1 - out.area[0], float(c->width) / f.width); out.area[3] = std::min(1 - out.area[1], float(c->height) / f.height);
    menu.placed(out.area);
    return 1;
  }
};
const M7DrawMediaV1 *picture() {
  static const M7DrawMediaV1 table = [] {
    M7DrawMediaV1 t{};
    t.base.version = M7_MEDIA_ABI; t.base.size = sizeof(t);
    t.base.id = "core.video-draw.xanderfrangos.moonlight-menu"; t.base.contract = "video-draw/1";
    t.base.open = [](const M7OpenV1 *info) -> void * {
      std::unique_ptr<Card> c(new Card);
      c->overlay = overlay_open(info);
      if (!c->overlay || !c->gdi.ok) return nullptr;
      menu.drawing(true);
      return c.release();
    };
    t.base.close = [](void *p) { delete static_cast<Card *>(p); };
    t.layer = [](void *p, const M7DrawFrameV1 *f, M7LayerV1 *out) -> int32_t { return static_cast<Card *>(p)->draw(*f, *out); };
    t.redraw = [](void *, uint64_t) -> int32_t { return menu.stale(); };
    return t;
  }();
  return &table;
}
}

extern "C" M7_MEDIA_EXPORT const M7MediaV1 *m7_get_provider_v1(const char *contract) {
  if (!std::strcmp(contract, "controller-source/1")) return &source()->controller.base;
  if (!std::strcmp(contract, "desktop-input/1")) return &keys()->base;
  if (!std::strcmp(contract, "video-draw/1")) return &picture()->base;
  return nullptr;
}
