// Ordinary controllers through SDL2, in the SDL2.dll Tsuki already uses.
// Everything here runs on Tsuki's viewer thread.
#pragma once
#include <SDL.h>
#include <memory>
#include <vector>
#include "pad_identity.h"
#include "players.h"
#include "provider_extensions.h"

enum : uint16_t { CAN_RUMBLE = 0x2, CAN_RUMBLE_TRIGGERS = 0x4, HAS_TOUCHPAD = 0x8, HAS_ACCEL = 0x10, HAS_GYRO = 0x20 };

struct Rates { uint16_t hz[2] = {0, 0}; }; // how often the game wants acceleration and gyro, 0 is never

class SdlPads {
public:
  bool open(bool ignoreSteam) {
    // Keep reading while the window isn't focused. Tsuki decides what reaches the game.
    hint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    // PlayStation controllers over Bluetooth only send touch and motion after these.
    hint(SDL_HINT_JOYSTICK_HIDAPI_PS4_RUMBLE, "1");
    hint(SDL_HINT_JOYSTICK_HIDAPI_PS5_RUMBLE, "1");
    if (ignoreSteam) { // the Steam Controller driver opens these itself
      const char *now = SDL_GetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES);
      hint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES, ((now && *now ? std::string(now) + "," : std::string()) + "0x28de/0x1302,0x28de/0x1303,0x28de/0x1304").c_str());
    }
    started = SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0;
    return started;
  }
  ~SdlPads() {
    for (auto &c : pads) stop(*c);
    pads.clear();
    if (started) SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
    for (auto &h : hints) SDL_SetHint(h.name.c_str(), h.had ? h.before.c_str() : nullptr);
  }

  void read(std::vector<Pad> &out) {
    if (!started) return;
    SDL_GameControllerUpdate();
    SDL_LockJoysticks();
    for (size_t i = pads.size(); i--;)
      if (!SDL_GameControllerGetAttached(pads[i]->handle)) pads.erase(pads.begin() + long(i));
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
      const SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
      if (id < 0 || byId(id) || !SDL_IsGameController(i)) continue;
      if (SDL_GameController *handle = SDL_GameControllerOpen(i)) add(handle, id);
    }
    for (auto &c : pads) {
      c->pad.state = state(c->handle);
      out.push_back(c->pad);
    }
    SDL_UnlockJoysticks();
  }

  // Touchpad, motion and what the controller can do. False if it is gone.
  bool details(uint32_t device, const Rates &rates, M7PadDetailsV2 &d) {
    Controller *c = by(device);
    if (!c) return false;
    d.device = device; d.capabilities = c->can;
    if (c->can & HAS_TOUCHPAD)
      for (int f = 0; f < 2 && f < SDL_GameControllerGetNumTouchpadFingers(c->handle, 0); ++f) {
        Uint8 down = 0;
        float *at = d.contact[f];
        if (SDL_GameControllerGetTouchpadFinger(c->handle, 0, f, &down, &at[0], &at[1], &at[2]) || !down) { at[0] = at[1] = at[2] = 0; continue; }
        for (int i = 0; i < 3; ++i) at[i] = std::clamp(at[i], 0.0f, 1.0f); // Tsuki ends the stream on anything else
        d.fingers |= uint8_t(1 << f);
      }
    for (int kind = 0; kind < 2; ++kind) {
      if (!(c->can & (HAS_ACCEL << kind))) continue;
      const SDL_SensorType type = kind ? SDL_SENSOR_GYRO : SDL_SENSOR_ACCEL;
      const bool want = rates.hz[kind] != 0;
      if ((SDL_GameControllerIsSensorEnabled(c->handle, type) == SDL_TRUE) != want) {
        SDL_GameControllerSetSensorEnabled(c->handle, type, want ? SDL_TRUE : SDL_FALSE);
        c->due[kind] = 0; c->has[kind] = false;
      }
      if (!want) continue;
      const Uint64 now = SDL_GetTicks64();
      if (now >= c->due[kind]) {
        float v[3];
        if (!SDL_GameControllerGetSensorData(c->handle, type, v, 3) && std::isfinite(v[0] + v[1] + v[2])) {
          for (int i = 0; i < 3; ++i) c->sensor[kind][i] = kind ? v[i] * 57.29577951f : v[i]; // the game expects degrees
          c->has[kind] = true;
        }
        c->due[kind] = now + (1000u + rates.hz[kind] - 1) / rates.hz[kind];
      }
      if (!c->has[kind]) continue;
      std::copy(c->sensor[kind], c->sensor[kind] + 3, d.sensor[kind]);
      d.motion |= uint8_t(1 << kind);
    }
    return true;
  }
  // SDL2 only knows steps, not a percentage. Same values as Tsuki reports.
  bool battery(uint32_t device, uint8_t &state, uint8_t &percent) {
    Controller *c = by(device);
    if (!c) return false;
    switch (SDL_JoystickCurrentPowerLevel(SDL_GameControllerGetJoystick(c->handle))) {
      case SDL_JOYSTICK_POWER_WIRED: state = 3; percent = 255; break;
      case SDL_JOYSTICK_POWER_EMPTY: state = 2; percent = 5; break;
      case SDL_JOYSTICK_POWER_LOW: state = 2; percent = 20; break;
      case SDL_JOYSTICK_POWER_MEDIUM: state = 2; percent = 50; break;
      case SDL_JOYSTICK_POWER_FULL: state = 2; percent = 90; break;
      default: state = 0; percent = 255;
    }
    return true;
  }
  void rumble(uint32_t device, uint16_t low, uint16_t high, uint32_t ms = 30000) {
    if (Controller *c = by(device)) SDL_GameControllerRumble(c->handle, low, high, ms);
  }
  void rumbleTriggers(uint32_t device, uint16_t left, uint16_t right) {
    if (Controller *c = by(device)) SDL_GameControllerRumbleTriggers(c->handle, left, right, 30000);
  }
  SDL_GameController *handle(uint32_t device) { Controller *c = by(device); return c ? c->handle : nullptr; }
  void stop(uint32_t device) { if (Controller *c = by(device)) stop(*c); }

private:
  struct Controller {
    Pad pad;
    SDL_JoystickID id;
    SDL_GameController *handle;
    uint16_t can = 0;
    Uint64 due[2] = {0, 0};
    bool has[2] = {false, false};
    float sensor[2][3] = {};
    ~Controller() { SDL_GameControllerClose(handle); }
  };
  struct Hint { std::string name, before; bool had; };
  std::vector<std::unique_ptr<Controller>> pads;
  std::vector<Hint> hints;
  bool started = false;

  void hint(const char *name, const char *value) {
    const char *now = SDL_GetHint(name);
    hints.insert(hints.begin(), {name, now ? now : "", now != nullptr}); // undone last to first
    SDL_SetHint(name, value);
  }
  Controller *byId(SDL_JoystickID id) { for (auto &c : pads) if (c->id == id) return c.get(); return nullptr; }
  Controller *by(uint32_t device) { for (auto &c : pads) if (c->pad.device == device) return c.get(); return nullptr; }
  static void stop(Controller &c) {
    if (c.can & CAN_RUMBLE) SDL_GameControllerRumble(c.handle, 0, 0, 0);
    if (c.can & CAN_RUMBLE_TRIGGERS) SDL_GameControllerRumbleTriggers(c.handle, 0, 0, 0);
  }
  static uint32_t family(SDL_GameController *h) {
    const Uint16 vendor = SDL_GameControllerGetVendor(h), product = SDL_GameControllerGetProduct(h);
    if (vendor == 0x054c && (product == 0x0ce6 || product == 0x0df2)) return PlayStationPad; // SDL can miss DualSense and Edge
    switch (SDL_GameControllerGetType(h)) {
      case SDL_CONTROLLER_TYPE_XBOX360: case SDL_CONTROLLER_TYPE_XBOXONE: return XboxPad;
      case SDL_CONTROLLER_TYPE_PS3: case SDL_CONTROLLER_TYPE_PS4: case SDL_CONTROLLER_TYPE_PS5: return PlayStationPad;
      case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO: case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
      case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT: case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return NintendoPad;
      default: return UnknownPad;
    }
  }
  void add(SDL_GameController *h, SDL_JoystickID id) {
    std::unique_ptr<Controller> c(new Controller);
    c->handle = h; c->id = id;
    c->pad.device = uint32_t(id) * 2 + 1; // odd here, even for Steam Controllers
    c->pad.family = family(h);
    const char *name = SDL_GameControllerName(h);
    c->pad.name = name ? name : "Controller";
    // Windows calls some "Controller (Name)", and SDL takes off the first word
    std::string &n = c->pad.name;
    if (n.size() > 2 && n.front() == '(' && n.back() == ')') n = n.substr(1, n.size() - 2);
    const std::string key = padIdentity(h);
    c->pad.key = key;
    for (int n = 2; std::any_of(pads.begin(), pads.end(), [&](const auto &p) { return p->pad.key == c->pad.key; }); ++n) c->pad.key = key + "#" + std::to_string(n);
    if (SDL_GameControllerHasRumble(h)) c->can |= CAN_RUMBLE;
    if (SDL_GameControllerHasRumbleTriggers(h)) c->can |= CAN_RUMBLE_TRIGGERS;
    if (c->pad.family == PlayStationPad && SDL_GameControllerGetNumTouchpads(h) > 0) c->can |= HAS_TOUCHPAD;
    if (SDL_GameControllerHasSensor(h, SDL_SENSOR_ACCEL)) c->can |= HAS_ACCEL;
    if (SDL_GameControllerHasSensor(h, SDL_SENSOR_GYRO)) c->can |= HAS_GYRO;
    SDL_Log("[controllers] connected: %s", c->pad.name.c_str());
    pads.push_back(std::move(c));
  }
  static M7PadV1 state(SDL_GameController *h) {
    static const uint32_t map[SDL_CONTROLLER_BUTTON_MAX] = { // in SDL's order
      0x1000, 0x2000, 0x4000, 0x8000, BACK, GUIDE, START, 0x0040, 0x0080, L1, R1, 0x0001, 0x0002, 0x0004, 0x0008,
      0x200000, 0x010000, 0x020000, 0x040000, 0x080000, 0x100000};
    M7PadV1 s{};
    for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b)
      if (SDL_GameControllerGetButton(h, SDL_GameControllerButton(b))) s.buttons |= map[b];
    auto axis = [&](SDL_GameControllerAxis a) { return int(SDL_GameControllerGetAxis(h, a)); };
    auto trigger = [&](SDL_GameControllerAxis a) { return uint8_t((std::max(axis(a), 0) * 255 + 16383) / 32767); };
    auto up = [&](SDL_GameControllerAxis a) { return int16_t(std::min(-axis(a), 32767)); }; // SDL's down is positive
    s.lt = trigger(SDL_CONTROLLER_AXIS_TRIGGERLEFT); s.rt = trigger(SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
    s.lx = int16_t(axis(SDL_CONTROLLER_AXIS_LEFTX)); s.ly = up(SDL_CONTROLLER_AXIS_LEFTY);
    s.rx = int16_t(axis(SDL_CONTROLLER_AXIS_RIGHTX)); s.ry = up(SDL_CONTROLLER_AXIS_RIGHTY);
    return s;
  }
};
