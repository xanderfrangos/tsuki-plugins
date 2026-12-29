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
#else
  void *dll = dlopen(PLUGIN, RTLD_NOW | RTLD_LOCAL);
  if (!dll) std::printf("%s\n", dlerror());
  auto get = dll ? reinterpret_cast<StreamingGetProviderV1>(dlsym(dll, "streaming_get_provider_v1")) : nullptr;
#endif
  auto *table = get ? reinterpret_cast<const StreamingPadSourceV2 *>(get("controller-source/1")) : nullptr;
  check(table && table->controller.base.size == sizeof(*table), "the plugin loads");
  if (table) ordinary(table);
  SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
  return finish("controllers");
}
