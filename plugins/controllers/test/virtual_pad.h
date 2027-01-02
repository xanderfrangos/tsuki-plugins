// SDL's virtual controllers, and the controller half called the way Tsuki does.
#pragma once
#include <SDL.h>
#include <vector>
#include "provider_extensions.h"

struct Virtual {
  SDL_Joystick *stick = nullptr;
  int rumble[2] = {-1, -1}, triggers[2] = {-1, -1};
  Virtual(const char *name, Uint16 vendor, Uint16 product) {
    SDL_VirtualJoystickDesc d;
    SDL_zero(d);
    d.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION; d.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
    d.naxes = SDL_CONTROLLER_AXIS_MAX; d.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
    d.vendor_id = vendor; d.product_id = product; d.name = name; d.userdata = this;
    d.Rumble = [](void *me, Uint16 low, Uint16 high) { auto *v = static_cast<Virtual *>(me); v->rumble[0] = low; v->rumble[1] = high; return worked(); };
    d.RumbleTriggers = [](void *me, Uint16 l, Uint16 r) { auto *v = static_cast<Virtual *>(me); v->triggers[0] = l; v->triggers[1] = r; return worked(); };
    stick = SDL_JoystickOpen(SDL_JoystickAttachVirtualEx(&d));
    for (int a : {SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_CONTROLLER_AXIS_TRIGGERRIGHT}) SDL_JoystickSetVirtualAxis(stick, a, SDL_JOYSTICK_AXIS_MIN);
  }
  ~Virtual() { unplug(); }
  // SDL2 wants 0 here. The SDL2 that is made of SDL3 passes the answer on to it, where 0 means it failed.
  static int worked() { SDL_version v; SDL_GetVersion(&v); return v.minor == 32 && v.patch >= 50; }
  void unplug() {
    if (!stick) return;
    const SDL_JoystickID id = SDL_JoystickInstanceID(stick);
    SDL_JoystickClose(stick);
    for (int i = 0; i < SDL_NumJoysticks(); ++i) if (SDL_JoystickGetDeviceInstanceID(i) == id) { SDL_JoystickDetachVirtual(i); break; }
    stick = nullptr;
  }
  void button(int b, int down) { SDL_JoystickSetVirtualButton(stick, b, Uint8(down)); }
  void axis(int a, int v) { SDL_JoystickSetVirtualAxis(stick, a, Sint16(v)); }
};

struct Plugin {
  const StreamingPadSourceV2 *t; void *p; StreamingControllerV1 out[16];
  explicit Plugin(const StreamingPadSourceV2 *table, uint32_t flags = 0) : t(table) {
    StreamingSettingV1 none{};
    StreamingOpenV1 info{}; info.size = sizeof(info); info.settings = &none; info.flags = flags;
    p = t->controller.base.open(&info);
  }
  ~Plugin() { if (p) t->controller.base.close(p); }
  int poll() { return t->controller.base.controllers(p, out, 16); }
  int count() { return t->controller.base.controllers(p, out, 16); }
  bool attached(int i) { return t->attached(p, uint8_t(i)) == 1; }
  void send(uint32_t kind, uint16_t low, uint16_t high, uint16_t ms = 0) {
    StreamingFeedbackV1 f{}; f.kind = kind; f.low = low; f.high = high; f.duration_ms = ms;
    t->feedback(p, &f);
  }
};

