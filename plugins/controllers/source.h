// The controller half as Tsuki calls it, on its viewer thread.
#pragma once
#include <cstdio>
#include <memory>
#include "controllers.h"

namespace {
Menu menu; // shared by all parts of the plugin

Controllers *self(void *p) { return static_cast<Controllers *>(p); }

void *open(const StreamingOpenV1 *info) {
  try {
    std::unique_ptr<Controllers> c(new Controllers(menu));
    if (c->open(info ? info->settings : nullptr, info && info->flags & STREAMING_OPEN_ISOLATED)) return c.release();
    std::fprintf(stderr, "[controllers] SDL could not start: %s\n", SDL_GetError());
  } catch (...) {}
  return nullptr;
}

// An error from any of these ends the stream, so they never report one.
const StreamingPadSourceV2 *source(const char *id) {
  static const StreamingPadSourceV2 table = [id] {
    StreamingPadSourceV2 t{};
    StreamingMediaV1 &base = t.controller.base;
    base.version = STREAMING_MEDIA_ABI; base.size = sizeof(t);
    base.id = id; base.contract = "controller-source/1";
    base.capabilities = STREAMING_ROLE_V2 | STREAMING_CONTROLLER_BATTERY;
    base.open = open;
    base.close = [](void *p) { delete self(p); };
    base.controllers = [](void *p, StreamingControllerV1 *out, uint32_t capacity) -> int32_t { return self(p)->poll(out, int(capacity)); };
    t.controller.battery = [](void *p, uint8_t *state, uint8_t *percent) -> int32_t { return self(p)->battery(0, *state, *percent); };
    t.details = [](void *p, StreamingPadDetailsV2 *out) -> int32_t { return self(p)->details(*out); };
    t.feedback = [](void *p, const StreamingFeedbackV1 *f) { self(p)->feedback(*f); };
    t.attached = [](void *p, uint8_t index) -> int32_t { return self(p)->attached(index); };
    t.battery_at = [](void *p, uint8_t index, uint8_t *state, uint8_t *percent) -> int32_t { return self(p)->battery(index, *state, *percent); };
    return t;
  }();
  return &table;
}
}
