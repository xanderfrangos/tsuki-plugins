// The menu in the finished plugin: opened with virtual controllers and keys,
// painted on a real device, while watching what would reach the game. The rules
// are in test_pages.cpp. PLUGIN is the DLL,
// or the same library on Linux.
#define SDL_MAIN_HANDLED
#include "canvas.h"
#include <SDL.h>
#include <cmath>
#include <cstring>
#include <filesystem>
#include "check.h"
#include "look.h"
#include "players.h"
#include "save_png.h"
#include "test_screen.h"
#include "virtual_pad.h"

static const int W = 1920, H = 1080;
struct Screen { // the drawing half
  TestScreen at{W, H};
  const StreamingDrawMediaV1 *t; void *p = nullptr; StreamingLayerV1 out{};
  double slowest = 0;
  explicit Screen(const StreamingDrawMediaV1 *table) : t(table) { check(at.ready(), "there is a screen"); }
  bool open(const char *keys = "Start+Select+L1+R1") {
    const StreamingSettingV1 settings[] = {{"shortcut", keys}, {nullptr, nullptr}};
    StreamingDrawOpenV1 info{}; at.lend(info); info.base.settings = settings; p = t->base.open(&info.base); return p;
  }
  void close() { at.finish(); t->base.close(p); p = nullptr; out = {}; }
  int draw() {
    StreamingDrawFrameV1 f{};
    at.lend(f);
    const double from = testMs();
    const int did = t->layer(p, &f, &out);
    slowest = std::max(slowest, testMs() - from);
    return did;
  }
  bool shown() const { return out.area[2] > 0; }
  // Draws like Tsuki, whenever asked, until nothing more is coming. Returns how often it drew.
  int settle() {
    int drawn = 0;
    for (int quiet = 0; quiet < 25; ++quiet) {
      const int did = draw();
      check(did >= 0, "drawing works");
      if (did) { ++drawn; quiet = 0; }
      SDL_Delay(2);
    }
    check(!t->redraw(p, 0), "asks for nothing more");
    return drawn;
  }
  uint32_t pixel(int x, int y) { return at.read()[size_t(y) * W + x]; }
  void save(const char *path) { savePng(path, at.read().data(), W, H); }
  ~Screen() { if (p) close(); }
};
struct Window { // the input half, with Tsuki's rule for who gets an event
  const StreamingMapperV1 *t; void *p; Screen &screen; StreamingInputReportV1 out[16];
  Window(const StreamingMapperV1 *table, Screen &s) : t(table), screen(s) { p = t->base.open(nullptr); }
  ~Window() { t->base.close(p); }
  int send(uint32_t kind, uint32_t code, uint32_t modifiers = 0, int x = 0, int y = 0, uint32_t flags = 0, int dy = 0) {
    StreamingFocusedEventV1 e{}; e.base.kind = kind; e.base.code = code; e.base.modifiers = modifiers; e.base.width = uint32_t(W); e.base.height = uint32_t(H); e.base.x = x; e.base.y = y; e.base.dy = dy;
    e.base.flags = flags | (screen.shown() && kind != STREAMING_FOCUSED_POLL ? uint32_t(STREAMING_INPUT_LAYER) : 0);
    return t->map(p, &e, out, 16);
  }
  int key(uint32_t code, uint32_t modifiers = 0) { const int down = send(STREAMING_KEY_DOWN, code, modifiers); send(STREAMING_KEY_UP, code, modifiers); return down; }
  void shortcut(int down) { // Tsuki doesn't pass this one on, so it is only seen on its way in
    SDL_Event e{}; e.type = down ? SDL_KEYDOWN : SDL_KEYUP; e.key.keysym.scancode = SDL_SCANCODE_O; e.key.keysym.sym = SDLK_o; e.key.keysym.mod = KMOD_LCTRL | KMOD_LALT | KMOD_LSHIFT;
    SDL_PushEvent(&e);
  }
  int action() { const int n = send(STREAMING_FOCUSED_POLL, 0); return n == 1 && out[0].base.kind == STREAMING_LOCAL_ACTION ? out[0].base.x : -n; }
};

// The menu has the style of the launcher that Tsuki starts with
static void startsWith(bool gamepadUi) {
#ifdef _WIN32
  const std::filesystem::path file = programFolder() + L"UI\\core-plugins\\launcher-ui.json";
  std::filesystem::create_directories(file.parent_path());
  writeFile(file.wstring(), gamepadUi ? "{\"id\": \"core.launcher-ui.xanderfrangos.gamepad\"}" : "{}");
#else
  gamepadUi ? setenv("TSUKI_GAMEPAD_UI_STREAM", "{}", 1) : unsetenv("TSUKI_GAMEPAD_UI_STREAM");
#endif
  check(gamepadLauncher() == gamepadUi, "knows the launcher");
  check(tvStyle("Automatic") == gamepadUi && tvStyle(nullptr) == gamepadUi && tvStyle("TV") && !tvStyle("Desktop"), "a setting can pick the style instead");
}

int main() {
  SDL_SetMainReady();
  std::filesystem::create_directories(PICTURES);
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER)) { std::printf("SDL: %s\n", SDL_GetError()); return 1; }
  void *dll = SDL_LoadObject(PLUGIN);
  auto get = dll ? reinterpret_cast<StreamingGetProviderV1>(SDL_LoadFunction(dll, "streaming_get_provider_v1")) : nullptr;
  check(get != nullptr, "the plugin loads");
  if (!get) return finish("menu");
  const uint32_t DIMMED = 0xa8000000;
  for (const bool tv : {false, true}) {
    startsWith(tv);
    const std::string name = std::string(PICTURES) + (tv ? "/screen-tv" : "/screen-desktop");
    Virtual one("DualSense", 0x054c, 0x0ce6), two("Xbox", 0x045e, 0x028e);
    Plugin pads(reinterpret_cast<const StreamingPadSourceV2 *>(get("controller-source/1")));
    Screen screen(reinterpret_cast<const StreamingDrawMediaV1 *>(get("video-draw/1")));
    auto chord = [&](Virtual &v, int down) { for (int b : {SDL_CONTROLLER_BUTTON_START, SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER}) v.button(b, down); };
    auto quiet = [&] { bool q = true; for (int i = 0; i < 2; ++i) { const StreamingPadV1 &s = pads.out[i].state; q &= !s.buttons && !s.lt && !s.rt && !s.lx && !s.ly && !s.rx && !s.ry; } return q; };
    auto tap = [&](Virtual &v, int b) { v.button(b, 1); pads.poll(); const bool q = quiet(); v.button(b, 0); pads.poll(); return q; };

    chord(one, 1); pads.poll();
    check(pads.out[0].state.buttons == CHORD, "without the menu the four buttons still disconnect");
    chord(one, 0); pads.poll();
    check(screen.open(), "the drawing half opens");
    Window window(reinterpret_cast<const StreamingMapperV1 *>(get("desktop-input/1")), screen);
    check(screen.settle() == 0 && !screen.shown(), "nothing is drawn while it is closed");
    chord(two, 1); pads.poll();
    check(quiet() && pads.count() == 2, "opening it hides the four buttons, and nobody disconnects");
    check(screen.settle() >= 1 && screen.shown() && screen.out.flags == (STREAMING_LAYER_POINTER | STREAMING_LAYER_FOCUS) && screen.out.area[2] == 1 && screen.out.area[3] == 1, "shows the menu, which takes all input");
    check(screen.pixel(5, 5) == DIMMED && (screen.pixel(W / 2, H / 2) >> 24) > 0xf0, "over a darkened picture");
    screen.save((name + "-main.png").c_str());
    chord(two, 0); pads.poll();
    one.axis(SDL_CONTROLLER_AXIS_LEFTX, 30000); one.axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767); one.button(SDL_CONTROLLER_BUTTON_X, 1); pads.poll();
    check(quiet(), "the other player's buttons, sticks and triggers don't reach the game either");
    one.axis(SDL_CONTROLLER_AXIS_LEFTX, 0); one.axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768); one.button(SDL_CONTROLLER_BUTTON_X, 0); pads.poll();
    check(tap(one, SDL_CONTROLLER_BUTTON_DPAD_UP) && screen.settle() >= 1, "drawn again when the selection moves");
    check(tap(one, SDL_CONTROLLER_BUTTON_A) && screen.settle() == 1, "a new page");
    screen.save((name + "-advanced.png").c_str());
    check(tap(one, SDL_CONTROLLER_BUTTON_A) && screen.settle() == 0 && !screen.shown() && window.action() == STREAMING_LOCAL_STATS, "the first row shows the stats, and closes the menu");

    window.shortcut(1); window.shortcut(0);
    check(screen.settle() >= 1 && screen.shown(), "Ctrl+Alt+Shift+O opens it");
    check(window.key(4) == 0 && window.send(STREAMING_MOUSE_MOVE, 0, 0, 5, 5) == 0, "keys and the mouse stay in the menu");
    window.key(41); screen.settle();
    check(!screen.shown() && window.key(4) == STREAMING_DESKTOP_DEFAULT, "Escape closes it, and keys are the game's again");
    // Guide only reaches the game from the menu
    one.button(SDL_CONTROLLER_BUTTON_GUIDE, 1); pads.poll();
    check(quiet(), "the Guide button stays on this PC");
    one.button(SDL_CONTROLLER_BUTTON_GUIDE, 0); pads.poll();
    chord(one, 1); pads.poll(); chord(one, 0); pads.poll();
    for (int i = 0; i < 3; ++i) tap(one, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    tap(one, SDL_CONTROLLER_BUTTON_A);
    check(pads.out[0].state.buttons == GUIDE, "Press Guide Button sends it");
    SDL_Delay(320); window.send(STREAMING_FOCUSED_POLL, 0); pads.poll(); screen.settle();
    check(quiet() && !screen.shown(), "and lets it go");
    // Gamepad mouse mode, from the menu
    chord(one, 1); pads.poll(); chord(one, 0); pads.poll();
    tap(one, SDL_CONTROLLER_BUTTON_DPAD_DOWN); tap(one, SDL_CONTROLLER_BUTTON_DPAD_DOWN); tap(one, SDL_CONTROLLER_BUTTON_A);
    screen.settle();
    check(screen.shown() && screen.out.flags == 0 && screen.out.area[0] == 0 && screen.out.area[2] < 0.3f && screen.out.area[1] + screen.out.area[3] > 0.999f, "mouse mode shows a note in the corner that takes no input");
    screen.save((name + "-mouse.png").c_str());
    window.send(STREAMING_FOCUSED_POLL, 0); // Tsuki asks all the time, and movement is dropped when it hasn't for half a second
    one.axis(SDL_CONTROLLER_AXIS_RIGHTX, 30000); pads.poll(); SDL_Delay(30); pads.poll();
    const int moves = window.send(STREAMING_FOCUSED_POLL, 0);
    check(moves == 1 && window.out[0].base.kind == STREAMING_SEND_RELATIVE && window.out[0].base.x > 5 && quiet(), "and the stick moves the mouse");
    one.axis(SDL_CONTROLLER_AXIS_RIGHTX, 0); one.unplug(); pads.poll(); screen.settle();
    check(!screen.shown(), "until the controller is gone");
    std::printf("the slowest drawing call took %.2f ms\n", screen.slowest);
    // The stream ends with the menu open
    window.shortcut(1); screen.settle(); check(screen.shown(), "open at the end");
    screen.close();
    window.shortcut(1);
    check(window.key(18, 7) == STREAMING_DESKTOP_DEFAULT, "without a picture there is no menu");
    for (int i = 0; i < 10; ++i) { check(screen.open(), "opens again"); if (i % 2) screen.draw(); screen.close(); }
  }
  SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
  return finish("menu");
}
