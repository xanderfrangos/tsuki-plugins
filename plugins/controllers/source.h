// The controller half as Tsuki calls it, on its viewer thread.
#pragma once
#include <cstdio>
#include <memory>
#include "controllers.h"

namespace {
Menu menu; // shared by all parts of the plugin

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
const M7PadSourceV2 *source(const char *id) {
  static const M7PadSourceV2 table = [id] {
    M7PadSourceV2 t{};
    M7MediaV1 &base = t.controller.base;
    base.version = M7_MEDIA_ABI; base.size = sizeof(t);
    base.id = id; base.contract = "controller-source/1";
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
}
