// The finished plugin, called the way Tsuki does, with SDL's virtual
// controllers and a made-up Steam Controller. PLUGIN is the built DLL.
#define SDL_MAIN_HANDLED
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include <SDL.h>
#include <cmath>
#include <functional>
#include <memory>
#include "steam_pads.h"
#include "check.h"
#include "virtual_pad.h"

static void ordinary(const M7PadSourceV2 *table) {
  Virtual xbox("Xbox", 0x045e, 0x028e), sony("DualSense", 0x054c, 0x0ce6);
  {
    Plugin c(table, {{"steam", "false"}});
    check(c.p != nullptr, "opens");
    check(c.poll() == 2 && c.out[0].family == PlayStationPad && c.out[1].family == XboxPad, "two controllers, PlayStation first");
    check(c.attached(1) && !c.attached(2), "the second one is passed on, a third is not");
    sony.button(SDL_CONTROLLER_BUTTON_A, 1); sony.button(SDL_CONTROLLER_BUTTON_GUIDE, 1);
    sony.axis(SDL_CONTROLLER_AXIS_LEFTY, -32768); sony.axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT, 32767);
    xbox.button(SDL_CONTROLLER_BUTTON_DPAD_UP, 1); xbox.axis(SDL_CONTROLLER_AXIS_RIGHTX, -12345);
    c.poll();
    check(c.out[0].state.buttons == 0x1400 && c.out[0].state.ly == 32767 && c.out[0].state.lt == 255, "player one's buttons, stick and trigger");
    check(c.out[1].state.buttons == 1 && c.out[1].state.rx == -12345 && c.out[1].state.lt == 0, "player two's, apart from them");

    M7PadDetailsV2 d{};
    check(c.t->details(c.p, &d) == 1 && d.capabilities == (CAN_RUMBLE | CAN_RUMBLE_TRIGGERS), "says what player one's controller can do");
    uint8_t state = 9, percent = 9;
    check(c.t->controller.battery(c.p, &state, &percent) == 1 && state <= 5 && (percent <= 100 || percent == 255), "battery reading is valid");
    check(c.t->battery_at(c.p, 1, &state, &percent) == 1 && c.t->battery_at(c.p, 2, &state, &percent) == 0, "battery for player two only while there is one");
    c.send(M7_MOTORS, 1000, 2000); c.send(M7_TRIGGERS, 30, 40);
    check(sony.rumble[0] == 1000 && sony.rumble[1] == 2000 && xbox.rumble[0] == -1, "rumble reaches player one only");
    check(sony.triggers[0] == 30 && sony.triggers[1] == 40, "trigger rumble too");
    c.send(M7_FEEDBACK_RESET, 0, 0);
    check(sony.rumble[0] == 0 && sony.triggers[0] == 0, "a reset stops both");

    const uint32_t before = d.device;
    sony.unplug();
    check(c.poll() == 2 && c.out[0].state.buttons == 0 && c.out[1].state.buttons == 1 && c.attached(1), "unplugging player one releases it and leaves player two alone");
    check(c.t->details(c.p, &d) == 0, "no details without a controller");
    c.send(M7_MOTORS, 5, 5); // goes nowhere
    Virtual again("DualSense", 0x054c, 0x0ce6);
    again.button(SDL_CONTROLLER_BUTTON_X, 1);
    check(c.poll() == 2 && c.out[0].state.buttons == 0x4000, "plugged in again, it is player one again");
    check(c.t->details(c.p, &d) == 1 && d.device != before, "and counts as a new device");
    again.unplug();
  }
  xbox.button(SDL_CONTROLLER_BUTTON_DPAD_UP, 0);
  Virtual other("DualSense", 0x054c, 0x0ce6);
  {
    Plugin c(table, {{"steam", "false"}, {"players", "All play as player one"}, {"guide", "false"}});
    xbox.button(SDL_CONTROLLER_BUTTON_B, 1); other.button(SDL_CONTROLLER_BUTTON_Y, 1); other.button(SDL_CONTROLLER_BUTTON_GUIDE, 1);
    check(c.poll() == 1 && c.out[0].state.buttons == 0xa000 && !c.attached(1), "both play as player one, without Guide");
  }
  {
    Plugin c(table, {{"steam", "false"}, {"leave_out", "PlayStation"}});
    check(c.poll() == 1 && c.out[0].family == XboxPad, "leaves out PlayStation controllers");
    c.send(M7_MOTORS, 7, 7);
  }
  check(xbox.rumble[0] == 0, "closing stops the rumble");
  // Open and close many times, as Tsuki does for each stream.
  // The Steam driver looks for real hardware, so it only gets two rounds.
  for (int i = 0; i < 20; ++i) { Plugin c(table, {{"steam", i < 2 ? "true" : "false"}}); check(c.poll() >= 2, "opens again"); }
}

// A Steam Controller that answers like the fork's test device.
struct FakeHid : SteamHidDevice {
  std::vector<std::vector<uint8_t>> *writes;
  explicit FakeHid(std::vector<std::vector<uint8_t>> *w) : writes(w) {}
  int read(uint8_t *, int, int) override { return 0; }
  int write(const uint8_t *d, int n) override { writes->emplace_back(d, d + n); return n; }
  int sendFeatureReport(const uint8_t *, int n) override { return n; }
  int getFeatureReport(uint8_t *b, int n) override { std::memset(b, 0, size_t(n)); b[0] = 1; return 3; }
};
struct FakeTransport : SteamHidTransport {
  std::vector<std::vector<uint8_t>> writes;
  std::vector<SteamHidDeviceInfo> enumerate() override {
    SteamHidDeviceInfo i; i.path = "fake"; i.vendorId = 0x28de; i.productId = 0x1302; i.interfaceNumber = 0; i.usagePage = 0xff00;
    return {i};
  }
  std::unique_ptr<SteamHidDevice> open(const SteamHidDeviceInfo &) override { return std::unique_ptr<SteamHidDevice>(new FakeHid(&writes)); }
};
static void put(std::vector<uint8_t> &r, int at, int v) { r[size_t(at)] = uint8_t(v); r[size_t(at) + 1] = uint8_t(v >> 8); }

static void steam(bool split) {
  SteamPads pads;
  FakeTransport transport;
  SteamControllerConfig config; config.splitPads = split;
  SteamControllerManager manager(transport, config, 500, &pads);
  pads.find = [&](int id) { return manager.find(id); };
  uint64_t now = SteamController::nowMs();
  manager.service(now);
  std::vector<Pad> seen;
  pads.read(seen);
  check(seen.empty(), "nothing before the controller reports");
  auto link = manager.links().at(0);

  std::vector<uint8_t> r(54, 0);
  r[0] = 0x42;
  const uint32_t buttons = 1u << SteamControllerCore::BTN_A | 1u << SteamControllerCore::BTN_GRIP_R_TOP | 1u << SteamControllerCore::BTN_LPAD_TOUCH | 1u << SteamControllerCore::BTN_RPAD_TOUCH;
  for (int i = 0; i < 4; ++i) r[size_t(i) + 2] = uint8_t(buttons >> (8 * i));
  put(r, 6, 32767); put(r, 10, 16384);                                                             // left trigger, left stick
  put(r, 18, -16384); put(r, 20, 16384); put(r, 22, 16384); put(r, 24, 16384); put(r, 26, -16384); // both trackpads
  put(r, 34, 100); put(r, 36, -200); put(r, 38, 16384); put(r, 40, -3000); put(r, 42, 2000); put(r, 44, 1000);
  link->handleReport(r.data(), int(r.size()), now);
  for (int i = 0; i < 100 && manager.service(now) <= now; ++i) {}
  pads.read(seen);
  check(seen.size() == 1 && seen[0].family == SteamPad && seen[0].device % 2 == 0, "one Steam Controller");
  if (seen.empty()) return;
  const uint32_t device = seen[0].device;
  check((seen[0].state.buttons & 0x11000) == 0x11000 && seen[0].state.lt == 255 && seen[0].state.lx > 16000, "buttons, a grip as a paddle, trigger and stick");

  M7PadDetailsV2 d{};
  M7SurfaceV1 s{};
  check(pads.details(device, d) && !(d.capabilities & (0x1 | 0x40 | 0x4000)), "leaves out what Tsuki refuses");
  check(split ? d.fingers == 3 && !pads.surface(device, s) : d.fingers == 1 && pads.surface(device, s) && s.fingers == 1, "both trackpads");
  bool inside = true;
  for (auto &f : d.contact) for (float v : f) inside &= v >= 0 && v <= 1;
  check(inside, "touches are between 0 and 1");
  check(d.motion == 0, "no motion until the game asks");
  pads.rate(device, 0, 100); pads.rate(device, 1, 100);
  link->handleReport(r.data(), int(r.size()), now += 20);
  check(pads.details(device, d) && d.motion == 3 && d.sensor[1][0] != 0, "motion once it does");

  const uint8_t battery[15] = {0x43, 2, 76};
  link->handleReport(battery, sizeof(battery), now);
  uint8_t state = 9, percent = 9;
  check(pads.battery(device, state, percent) && state <= 5 && percent == 76, "battery");
  transport.writes.clear();
  pads.rumble(device, 20000, 30000);
  for (int i = 0; i < 100 && manager.service(now) <= now; ++i) {}
  check(!transport.writes.empty() && transport.writes[0][0] == 0x80, "rumble reaches the controller");

  M7PadDetailsV2 up{};
  for (int i = 0; i < 4; ++i) r[size_t(i) + 2] = 0;
  link->handleReport(r.data(), int(r.size()), now += 10);
  check(pads.details(device, up) && up.fingers == 0, "lifting both fingers");
  manager.stop(now);
  link.reset();
  seen.clear(); pads.read(seen);
  check(seen.empty(), "gone after the driver stops");
}

int main() {
  SDL_SetMainReady();
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER)) { std::printf("SDL: %s\n", SDL_GetError()); return 1; }
#ifdef _WIN32
  HMODULE dll = LoadLibraryA(PLUGIN);
  auto get = dll ? reinterpret_cast<M7GetProviderV1>(reinterpret_cast<void *>(GetProcAddress(dll, "m7_get_provider_v1"))) : nullptr;
#else
  void *dll = dlopen(PLUGIN, RTLD_NOW | RTLD_LOCAL);
  if (!dll) std::printf("%s\n", dlerror());
  auto get = dll ? reinterpret_cast<M7GetProviderV1>(dlsym(dll, "m7_get_provider_v1")) : nullptr;
#endif
  auto *table = get ? reinterpret_cast<const M7PadSourceV2 *>(get("controller-source/1")) : nullptr;
  check(table && table->controller.base.size == sizeof(*table), "the plugin loads");
  if (table) ordinary(table);
  steam(true);
  steam(false);
  SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
  return finish("controllers");
}
