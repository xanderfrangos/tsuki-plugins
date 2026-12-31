// Ordinary controllers through SDL2, in the SDL2.dll Tsuki already uses.
// Everything here runs on Tsuki's viewer thread.
#pragma once
#include <SDL.h>
#include <algorithm>
#include <map>
#include <memory>
#include <vector>
#include "pad_identity.h"
#include "players.h"
#include "provider_extensions.h"

enum : uint16_t { CAN_RUMBLE = 0x2, CAN_RUMBLE_TRIGGERS = 0x4, HAS_TOUCHPAD = 0x8, HAS_ACCEL = 0x10, HAS_GYRO = 0x20 };

struct Rates { uint16_t hz[2] = {0, 0}; }; // how often the game wants acceleration and gyro, 0 is never

class SdlPads {
public:
  bool open() {
    // Keep reading while the window isn't focused. Tsuki decides what reaches the game.
    hint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    // PlayStation controllers over Bluetooth only send touch and motion after these.
    hint(SDL_HINT_JOYSTICK_HIDAPI_PS4_RUMBLE, "1");
    hint(SDL_HINT_JOYSTICK_HIDAPI_PS5_RUMBLE, "1");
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
  bool details(uint32_t device, const Rates &rates, StreamingPadDetailsV2 &d) {
    Controller *c = by(device);
    if (!c) return false;
    d.device = device; d.capabilities = c->can;
    if (const StreamingPadSnapshotV1 *from = sharedBy(*c)) return detailsFrom(*from, *c, rates, d);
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
    if (const StreamingPadSnapshotV1 *from = sharedBy(*c)) {
      if (!(from->capabilities & STREAMING_PAD_POWER)) return false;
      state = from->battery_state; percent = from->battery_percent;
      return true;
    }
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
  // In Tsuki's sandbox, the controllers here are copies with buttons, sticks and rumble. The rest
  // comes on the side, for those the user shares. It belongs to the nth copy, counted by age: Tsuki
  // makes them in that order, and makes them again when the order changes.
  void shared(const StreamingPadSnapshotV1 *pads_, uint32_t count) {
    std::vector<StreamingPadSnapshotV1> before;
    before.swap(told);
    if (!pads_) return;
    std::vector<SDL_JoystickID> copies;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) if (const SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i); id >= 0 && SDL_IsGameController(i)) copies.push_back(id);
    std::sort(copies.begin(), copies.end());
    for (uint32_t i = 0; i < std::min(count, 16u); ++i) if (pads_[i].token && pads_[i].slot < 16) told.push_back(pads_[i]);
    std::map<uint32_t, SDL_JoystickID> now;
    std::vector<SDL_JoystickID> taken;
    for (const auto &p : told) // one that was there before kept its copy
      if (const auto at = belongs.find(p.token); at != belongs.end() && std::binary_search(copies.begin(), copies.end(), at->second)) { now[p.token] = at->second; taken.push_back(at->second); }
    for (const auto &p : told) {
      if (now.count(p.token)) continue;
      const auto free = [&](SDL_JoystickID id) { return std::find(taken.begin(), taken.end(), id) == taken.end(); };
      SDL_JoystickID id = p.slot < copies.size() && free(copies[p.slot]) ? copies[p.slot] : -1;
      for (size_t n = copies.size(); id < 0 && n--;) if (free(copies[n])) id = copies[n]; // it took the place of another, so it is the newest
      if (id >= 0) { now[p.token] = id; taken.push_back(id); }
    }
    belongs = std::move(now);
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
  std::vector<StreamingPadSnapshotV1> told;
  std::map<uint32_t, SDL_JoystickID> belongs; // what is told, by its number there
  std::vector<Hint> hints;
  bool started = false;

  const StreamingPadSnapshotV1 *sharedBy(const Controller &c) const {
    for (const auto &p : told) if (const auto at = belongs.find(p.token); at != belongs.end() && at->second == c.id) return &p;
    return nullptr;
  }
  static bool detailsFrom(const StreamingPadSnapshotV1 &from, const Controller &c, const Rates &rates, StreamingPadDetailsV2 &d) {
    d.capabilities |= from.capabilities & (HAS_ACCEL | HAS_GYRO | (c.pad.family == PlayStationPad ? HAS_TOUCHPAD : 0));
    if (d.capabilities & HAS_TOUCHPAD)
      for (int f = 0; f < 2; ++f) {
        if (!(from.fingers[0] & 1 << f)) continue;
        for (int i = 0; i < 3; ++i) d.contact[f][i] = std::clamp(from.contact[0][f][i], 0.0f, 1.0f);
        d.fingers |= uint8_t(1 << f);
      }
    for (int kind = 0; kind < 2; ++kind) {
      if (!rates.hz[kind] || !(from.motion & 1 << kind)) continue;
      std::copy(from.sensor[kind], from.sensor[kind] + 3, d.sensor[kind]);
      d.motion |= uint8_t(1 << kind);
    }
    return true;
  }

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
      default: break;
    }
    // SDL doesn't know which kind it is, but who made it may tell
    return vendor == 0x045e ? XboxPad : vendor == 0x054c ? PlayStationPad : vendor == 0x057e ? NintendoPad : UnknownPad;
  }
  void add(SDL_GameController *h, SDL_JoystickID id) {
    std::unique_ptr<Controller> c(new Controller);
    c->handle = h; c->id = id;
    c->pad.device = uint32_t(id) + 1;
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
  static StreamingPadV1 state(SDL_GameController *h) {
    static const uint32_t map[SDL_CONTROLLER_BUTTON_MAX] = { // in SDL's order
      0x1000, 0x2000, 0x4000, 0x8000, BACK, GUIDE, START, 0x0040, 0x0080, L1, R1, 0x0001, 0x0002, 0x0004, 0x0008,
      0x200000, 0x010000, 0x020000, 0x040000, 0x080000, 0x100000};
    StreamingPadV1 s{};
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
