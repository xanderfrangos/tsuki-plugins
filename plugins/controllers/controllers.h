// The controller half of the plugin: settings, both kinds of controllers and
// what the game sends back.
#pragma once
#if defined(_WIN32) || defined(TSUKI_MENU) // see linux/CMakeLists.txt
#include "menu.h"
#else
#include "no_menu.h"
#endif
#include "players.h"
#include "sdl_pads.h"
#include "steam_pads.h"

class Controllers {
public:
  explicit Controllers(Menu &shared) : menu(shared) {}
  ~Controllers() { menu.playing(false); }
  bool open(const M7SettingV1 *settings) {
    auto is = [&](const char *key, const char *value) { const char *v = m7_setting(settings, key); return v && !std::strcmp(v, value); };
    players.merge = is("players", "All play as player one");
    players.order = is("order", "First connected first") ? Players::FirstConnected : is("order", "First to press a button") ? Players::FirstPressed : Players::OthersBeforeXbox;
    players.leaveOut = is("leave_out", "Xbox, while another kind is connected") ? Players::SpareXbox : is("leave_out", "Xbox") ? Players::AllXbox :
                       is("leave_out", "PlayStation") ? Players::AllPlayStation : is("leave_out", "Nintendo") ? Players::AllNintendo : Players::Nobody;
    guide = !is("guide", "false");
    const Json chosen = Json::parse(Menu::savedOrder());
    for (const auto &one : chosen["order"].members) players.listed.push_back(one.second.text);
    for (const auto &one : chosen["off"].members) players.off.push_back(one.second.text);
    const bool steam = is("steam", "true");
    if (!sdl.open(steam)) return false;
    if (steam) {
      SteamControllerConfig config;
      config.motion = !is("steam_motion", "false");
      config.splitPads = !is("steam_pads", "Two touchpads");
      config.grips = is("steam_grips", "PlayStation buttons") ? SteamControllerConfig::GripsDs4 : is("steam_grips", "Off") ? SteamControllerConfig::GripsOff : SteamControllerConfig::GripsPaddles;
      steamPads.open(config);
    }
    menu.playing(true);
    return true;
  }

  int32_t poll(M7ControllerV1 *out, int capacity) {
    pads.clear();
    sdl.read(pads);
    steamPads.read(pads);
    for (Pad &pad : pads) if (!guide) pad.state.buttons &= ~uint32_t(GUIDE);
    const uint64_t ms = SDL_GetTicks64();
    menu.filter(pads, ms);
    players.update(pads);
    if (players.device(0) != primary) {
      primary = players.device(0);
      // The game asked for motion once. A different controller has to be told.
      if (steam(primary)) for (int kind = 0; kind < 2; ++kind) steamPads.rate(primary, kind, rates.hz[kind]);
    }
    // Tsuki shows or hides its stats when player one presses these, if it is listening.
    const bool chord = (players.out[0].state.buttons & STATS) == STATS, listening = background || !SDL_WasInit(SDL_INIT_VIDEO) || SDL_GetKeyboardFocus();
    if (chord && !statsHeld && listening) if (auto tell = reinterpret_cast<void (*)()>(Menu::graphs("tsuki_graphs_stats_toggled_v1"))) tell();
    statsHeld = chord;
    const int n = std::min(players.count, capacity);
    std::copy(players.out, players.out + n, out);
    if (const uint32_t extra = capacity > 0 ? menu.presses(ms) : 0) {
      if (!n) out[0] = M7ControllerV1{};
      out[0].state.buttons |= extra;
      return std::max(n, 1);
    }
    return n;
  }
  bool attached(int index) const { return index < players.count && players.device(index) != 0; }
  bool details(M7PadDetailsV2 &d) {
    if (!primary || !(steam(primary) ? steamPads.details(primary, d) : sdl.details(primary, rates, d))) return false;
    if (menu.isOpen()) d.fingers = d.motion = 0;
    return true;
  }
  bool surface(M7SurfaceV1 &s) {
    if (!steam(primary) || !steamPads.surface(primary, s)) return false;
    if (menu.isOpen()) s.fingers = 0;
    return true;
  }
  bool battery(int index, uint8_t &state, uint8_t &percent) {
    const uint32_t device = players.device(index);
    return device && (steam(device) ? steamPads.battery(device, state, percent) : sdl.battery(device, state, percent));
  }
  int32_t attributes(uint8_t *out, uint32_t capacity) { return steam(primary) ? steamPads.attributes(primary, out, capacity) : 0; }

  // Tsuki only passes on what the game sends to player one.
  void feedback(const M7FeedbackV1 &f) {
    switch (f.kind) {
      case M7_FEEDBACK_RESET: // focus changed, or another controller became player one
        if (shaking) steam(shaking) ? steamPads.rumble(shaking, 0, 0) : sdl.stop(shaking);
        shaking = 0;
        break;
      case M7_MOTORS: case M7_LOCAL_MOTORS:
        shaking = primary;
        if (steam(primary)) steamPads.rumble(primary, f.low, f.high);
        else sdl.rumble(primary, f.low, f.high, f.kind == M7_LOCAL_MOTORS ? f.duration_ms : 30000);
        break;
      case M7_TRIGGERS:
        shaking = primary;
        sdl.rumbleTriggers(primary, f.low, f.high);
        break;
      case M7_DEVICE_REPORT:
        if (steam(primary)) steamPads.haptic(primary, f.data, f.bytes);
        break;
      case M7_MOTION_RATE: // low is 1 for acceleration, 2 for gyro
        if (f.low < 1 || f.low > 2) break;
        rates.hz[f.low - 1] = f.high;
        if (steam(primary)) steamPads.rate(primary, f.low - 1, f.high);
        break;
      default: break;
    }
  }

  SteamPads steamPads;
  Players players;

private:
  Menu &menu;
  SdlPads sdl;
  std::vector<Pad> pads;
  Rates rates;
  uint32_t primary = 0, shaking = 0; // devices
  bool guide = true, statsHeld = false, background = StreamArgs::read().background;

  static bool steam(uint32_t device) { return device && device % 2 == 0; }
};
