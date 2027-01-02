// The finished plugin, called the way Tsuki does, with SDL's virtual
// controllers. PLUGIN is the built DLL.
#define SDL_MAIN_HANDLED
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include <SDL.h>
#include <filesystem>
#include <fstream>
#include "check.h"
#include "sdl_pads.h"
#include "json.h"
#include "virtual_pad.h"

static std::filesystem::path home; // instead of the real settings
static void page(const std::string &saved) {
  const auto folder = home / "tsuki" / "xanderfrangos";
  std::filesystem::create_directories(folder);
  std::ofstream(folder / "controllers.json", std::ios::binary) << saved;
}

static void ordinary(const StreamingPadSourceV2 *table) {
  Virtual xbox("Xbox", 0x045e, 0x028e), sony("DualSense", 0x054c, 0x0ce6);
  {
    Plugin c(table);
    check(c.p != nullptr, "opens");
    check(c.poll() == 2 && c.out[0].family == PlayStationPad && c.out[1].family == XboxPad, "two controllers, PlayStation first");
    check(c.attached(1) && !c.attached(2), "the second one is passed on, a third is not");
    sony.button(SDL_CONTROLLER_BUTTON_A, 1); sony.button(SDL_CONTROLLER_BUTTON_GUIDE, 1);
    sony.axis(SDL_CONTROLLER_AXIS_LEFTY, -32768); sony.axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT, 32767);
    xbox.button(SDL_CONTROLLER_BUTTON_DPAD_UP, 1); xbox.axis(SDL_CONTROLLER_AXIS_RIGHTX, -12345);
    c.poll();
    check(c.out[0].state.buttons == 0x1000 && c.out[0].state.ly == 32767 && c.out[0].state.lt == 255, "player one's buttons, stick and trigger, without Guide");
    check(c.out[1].state.buttons == 1 && c.out[1].state.rx == -12345 && c.out[1].state.lt == 0, "player two's, apart from them");

    StreamingPadDetailsV2 d{};
    check(c.t->details(c.p, &d) == 1 && d.capabilities == (CAN_RUMBLE | CAN_RUMBLE_TRIGGERS), "says what player one's controller can do");
    uint8_t state = 9, percent = 9;
    check(c.t->controller.battery(c.p, &state, &percent) == 1 && state <= 5 && (percent <= 100 || percent == 255), "battery reading is valid");
    check(c.t->battery_at(c.p, 1, &state, &percent) == 1 && c.t->battery_at(c.p, 2, &state, &percent) == 0, "battery for player two only while there is one");
    c.send(STREAMING_MOTORS, 1000, 2000); c.send(STREAMING_TRIGGERS, 30, 40);
    check(sony.rumble[0] == 1000 && sony.rumble[1] == 2000 && xbox.rumble[0] == -1, "rumble reaches player one only");
    check(sony.triggers[0] == 30 && sony.triggers[1] == 40, "trigger rumble too");
    c.send(STREAMING_FEEDBACK_RESET, 0, 0);
    check(sony.rumble[0] == 0 && sony.triggers[0] == 0, "a reset stops both");

    const uint32_t before = d.device;
    sony.unplug();
    check(c.poll() == 2 && c.out[0].state.buttons == 0 && c.out[1].state.buttons == 1 && c.attached(1), "unplugging player one releases it and leaves player two alone");
    check(c.t->details(c.p, &d) == 0, "no details without a controller");
    c.send(STREAMING_MOTORS, 5, 5); // goes nowhere
    Virtual again("DualSense", 0x054c, 0x0ce6);
    again.button(SDL_CONTROLLER_BUTTON_X, 1);
    check(c.poll() == 2 && c.out[0].state.buttons == 0x4000, "plugged in again, it is player one again");
    check(c.t->details(c.p, &d) == 1 && d.device != before, "and counts as a new device");
    again.unplug();
  }
  xbox.button(SDL_CONTROLLER_BUTTON_DPAD_UP, 0);
  Virtual other("DualSense", 0x054c, 0x0ce6);
  // What the Gamepad UI's Controllers page saved
  std::string box, pad;
  {
    SdlPads sdl; std::vector<Pad> all;
    sdl.open(); sdl.read(all);
    for (const Pad &p : all) (p.family == XboxPad ? box : pad) = Json::quote(p.key);
  }
  page("{\"order\":[" + box + "," + pad + "],\"off\":[]}");
  {
    Plugin c(table);
    check(c.poll() == 2 && c.out[0].family == XboxPad && c.out[1].family == PlayStationPad, "follows the order of the Controllers page");
    c.send(STREAMING_MOTORS, 7, 7);
    check(xbox.rumble[0] == 7, "and rumble goes to its first controller");
  }
  page("{\"order\":[" + pad + "," + box + "],\"off\":[" + pad + "]}");
  {
    Plugin c(table);
    other.button(SDL_CONTROLLER_BUTTON_Y, 1);
    check(c.poll() == 1 && c.out[0].family == XboxPad && c.out[0].state.buttons == 0 && !c.attached(1), "a controller turned off there isn't passed on");
    other.button(SDL_CONTROLLER_BUTTON_Y, 0);
  }
  page("{}");
  check(xbox.rumble[0] == 0, "closing stops the rumble");
  // Open and close many times, as Tsuki does for each stream.
  for (int i = 0; i < 20; ++i) { Plugin c(table); check(c.poll() >= 2, "opens again"); }
}

// Tsuki's sandbox: every controller is a copy with the same name, and touch, motion and
// battery come on the side for those the user shares
static void copies(const StreamingPadSourceV2 *table, StreamingPadTelemetryV1 tell) {
  check(tell != nullptr, "takes what Tsuki shares");
  if (!tell) return;
  Virtual one("Stream controller", 0x054c, 0x0ce6), two("Stream controller", 0x045e, 0x028e);
  Plugin c(table);
  c.poll();
  auto pad = [](uint32_t token, uint8_t slot, uint8_t percent) {
    StreamingPadSnapshotV1 s{};
    s.token = token; s.slot = slot; s.battery_state = 2; s.battery_percent = percent;
    s.capabilities = STREAMING_PAD_POWER | STREAMING_PAD_TOUCH | STREAMING_PAD_ACCEL | STREAMING_PAD_GYRO;
    s.motion = 3; s.sensor[0][1] = 9.8f; s.sensor[1][2] = 45;
    s.fingers[0] = 2; s.contact[0][1][0] = 0.25f; s.contact[0][1][1] = 0.5f; s.contact[0][1][2] = 1.5f;
    return s;
  };
  uint8_t state = 0, percent = 0;
  auto battery = [&](int player) { return c.t->battery_at(c.p, uint8_t(player), &state, &percent) == 1 ? int(percent) : -1; };
  StreamingPadSnapshotV1 both[] = {pad(7, 0, 80), pad(8, 1, 30)};
  tell(c.p, both, 2); c.poll();
  StreamingPadDetailsV2 d{};
  check(c.t->details(c.p, &d) == 1 && (d.capabilities & (HAS_TOUCHPAD | HAS_ACCEL | HAS_GYRO)) == (HAS_TOUCHPAD | HAS_ACCEL | HAS_GYRO) && !d.motion, "player one has a touchpad and motion, which waits for the game to ask");
  check(d.fingers == 2 && d.contact[1][0] == 0.25f && d.contact[1][2] == 1 && !d.contact[0][0], "a finger on the touchpad");
  c.send(STREAMING_MOTION_RATE, 2, 100); d = {};
  check(c.t->details(c.p, &d) == 1 && d.motion == 2 && d.sensor[1][2] == 45 && !d.sensor[0][1], "gyro once the game wants it");
  check(battery(0) == 80 && battery(1) == 30, "each battery with the right player");
  tell(c.p, both + 1, 1); c.poll(); d = {};
  check(battery(1) == 30 && battery(0) != 80 && c.t->details(c.p, &d) == 1 && !d.motion && !(d.capabilities & HAS_GYRO), "nothing about one that isn't shared");
  tell(c.p, nullptr, 0); c.poll();
  check(battery(1) != 30, "and nothing at all once it stops");
  // The first is replaced, so its copy is now the newest, while the second keeps its own
  tell(c.p, both, 2);
  one.unplug(); Virtual again("Stream controller", 0x054c, 0x0ce6);
  both[0] = pad(9, 0, 55);
  tell(c.p, both, 2); c.poll();
  check(battery(0) == 55 && battery(1) == 30, "follows a controller that was replaced");
}

// Tsuki says that it is the sandbox when it opens the plugin, whatever the file is called
static void isolated(const StreamingPadSourceV2 *table, bool menu) {
  Virtual xbox("Stream controller", 0x045e, 0x028e), sony("Stream controller", 0x054c, 0x0ce6);
  const uint32_t all = 0x0330, opens = 0x0010 | 0x8000; // Start+Select+L1+R1, and Start+Y
  const auto hold = [&](int on) { for (const auto b : {SDL_CONTROLLER_BUTTON_START, SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER}) xbox.button(b, on), sony.button(b, on); };
  for (const uint32_t flags : {0u, uint32_t(STREAMING_OPEN_ISOLATED)}) {
    Plugin c(table, flags);
    c.poll();
    check(c.out[0].family == uint32_t(flags ? XboxPad : PlayStationPad), flags ? "the order the user set in Tsuki" : "PlayStation first");
    hold(1); c.poll();
    if (menu || !flags) check(c.out[0].state.buttons == (flags ? opens : all), flags ? "the shortcut becomes the one that Tsuki knows" : "and stays what it is elsewhere");
    hold(0); c.poll();
  }
}

int main(int, char **argv) {
  home = std::filesystem::absolute(argv[0]).string() + "-home";
  page("{}");
#ifdef _WIN32
  SetEnvironmentVariableW(L"LOCALAPPDATA", home.c_str());
#else
  setenv("XDG_DATA_HOME", home.c_str(), 1);
#endif
  SDL_SetMainReady();
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER)) { std::printf("SDL: %s\n", SDL_GetError()); return 1; }
#ifdef _WIN32
  HMODULE dll = LoadLibraryA(PLUGIN);
  auto get = dll ? reinterpret_cast<StreamingGetProviderV1>(reinterpret_cast<void *>(GetProcAddress(dll, "streaming_get_provider_v1"))) : nullptr;
  auto tell = dll ? reinterpret_cast<StreamingPadTelemetryV1>(reinterpret_cast<void *>(GetProcAddress(dll, "streaming_pad_telemetry_v1"))) : nullptr;
#else
  void *dll = dlopen(PLUGIN, RTLD_NOW | RTLD_LOCAL);
  if (!dll) std::printf("%s\n", dlerror());
  auto get = dll ? reinterpret_cast<StreamingGetProviderV1>(dlsym(dll, "streaming_get_provider_v1")) : nullptr;
  auto tell = dll ? reinterpret_cast<StreamingPadTelemetryV1>(dlsym(dll, "streaming_pad_telemetry_v1")) : nullptr;
#endif
  auto *table = get ? reinterpret_cast<const StreamingPadSourceV2 *>(get("controller-source/1")) : nullptr;
  check(table && table->controller.base.size == sizeof(*table), "the plugin loads");
  if (table) ordinary(table);
  if (table && (tell || !std::string(PLUGIN).find("replacement"))) copies(table, tell);
  if (table) isolated(table, tell != nullptr);
  SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
  return finish("controllers");
}
