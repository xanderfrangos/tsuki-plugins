// The controller half of the plugin: who plays, and what the game sends back.
#pragma once
#ifdef TSUKI_REPLACES // see replacement.cpp
#include "no_menu.h"
#else
#include "knock.h"
#include "menu.h"
#endif
#include "players.h"
#include "sdl_pads.h"

class Controllers {
public:
  explicit Controllers(Menu &shared) : menu(shared) {}
  ~Controllers() { menu.playing(false); }
  bool open(const StreamingSettingV1 *settings, bool isolated) { // in Tsuki's sandbox
#ifndef TSUKI_REPLACES
    const char *const keys = streaming_setting(settings, "sandbox_shortcut");
    knock.on = isolated && !(keys && !std::strcmp(keys, "Only Start+Y"));
    knock.how = shortcutNamed(keys);
#else
    (void)settings;
#endif
    players.asGiven = isolated;
    const Json chosen = Json::parse(Menu::savedOrder());
    for (const auto &one : chosen["order"].members) players.listed.push_back(one.second.text);
    for (const auto &one : chosen["off"].members) players.off.push_back(one.second.text);
    if (!sdl.open()) return false;
    menu.playing(true);
    return true;
  }

  int32_t poll(StreamingControllerV1 *out, int capacity) {
    pads.clear();
    sdl.read(pads);
    for (Pad &pad : pads) pad.state.buttons &= ~uint32_t(GUIDE); // stays on this PC, as in Tsuki. The menu can press it.
    const uint64_t ms = SDL_GetTicks64();
    menu.filter(pads, ms);
    players.update(pads);
    primary = players.device(0);
#ifndef TSUKI_REPLACES
    knock.look(players.out[0].state, primary, ms);
#endif
    // Tsuki shows or hides its stats when player one presses these, if it is listening.
    const bool chord = (players.out[0].state.buttons & STATS) == STATS, listening = background || !SDL_WasInit(SDL_INIT_VIDEO) || SDL_GetKeyboardFocus();
    if (chord && !statsHeld && listening) if (auto tell = reinterpret_cast<void (*)()>(Menu::graphs("tsuki_graphs_stats_toggled_v1"))) tell();
    statsHeld = chord;
    const int n = std::min(players.count, capacity);
    std::copy(players.out, players.out + n, out);
    if (const uint32_t extra = capacity > 0 ? menu.presses(ms) : 0) {
      if (!n) out[0] = StreamingControllerV1{};
      out[0].state.buttons |= extra;
      return std::max(n, 1);
    }
    return n;
  }
  bool attached(int index) const { return index < players.count && players.device(index) != 0; }
  bool details(StreamingPadDetailsV2 &d) {
    if (!primary || !sdl.details(primary, rates, d)) return false;
    if (menu.isOpen()) d.fingers = d.motion = 0;
    return true;
  }
  bool battery(int index, uint8_t &state, uint8_t &percent) {
    const uint32_t device = players.device(index);
    return device && sdl.battery(device, state, percent);
  }

  // Touch, motion and battery in Tsuki's sandbox, from the controllers the user shares with us
  void shared(const StreamingPadSnapshotV1 *pads, uint32_t count) { sdl.shared(pads, count); }

  // Tsuki only passes on what the game sends to player one.
  void feedback(const StreamingFeedbackV1 &f) {
    switch (f.kind) {
      case STREAMING_FEEDBACK_RESET: // focus changed, or another controller became player one
        if (shaking) sdl.stop(shaking);
        shaking = 0;
        break;
      case STREAMING_MOTORS: case STREAMING_LOCAL_MOTORS:
        shaking = primary;
        sdl.rumble(primary, f.low, f.high, f.kind == STREAMING_LOCAL_MOTORS ? f.duration_ms : 30000);
        break;
      case STREAMING_TRIGGERS:
        shaking = primary;
        sdl.rumbleTriggers(primary, f.low, f.high);
        break;
      case STREAMING_MOTION_RATE: // low is 1 for acceleration, 2 for gyro
        if (f.low == 1 || f.low == 2) rates.hz[f.low - 1] = f.high;
        break;
      default: break;
    }
  }

private:
  Players players;
  Menu &menu;
#ifndef TSUKI_REPLACES
  Knock knock;
#endif
  SdlPads sdl;
  std::vector<Pad> pads;
  Rates rates;
  uint32_t primary = 0, shaking = 0; // devices
  bool statsHeld = false, background = StreamArgs::read().background;
};
