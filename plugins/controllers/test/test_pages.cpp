// The menu's rules, without a screen: what opens it, which rows it has, what
// they do, and what the game gets meanwhile. Time is made up, so it runs at once.
// Started as "... stream 10.0.0.5 42 --pad=0,0,0,1 ..." like a stream of Tsuki's.
#define SDL_MAIN_HANDLED
#ifdef _WIN32
#include <windows.h>
#endif
#include <SDL.h>
#include "check.h"
#include "draw_provider.h"
#include "knock.h"
#include "menu.h"

#ifdef _WIN32
static void forget(const FilePath &file) { DeleteFileW(file.c_str()); }
static FilePath beside(const char *name) { return programFolder() + wide(name); }
static std::string utf8(const FilePath &file) { return narrow(file); }
#else
static void forget(const FilePath &file) { unlink(file.c_str()); }
static FilePath beside(const char *name) { return programFolder() + name; }
static std::string utf8(const FilePath &file) { return file; }
#endif

static uint64_t ms = 10000;
struct Rig {
  Menu m;
  std::vector<Pad> pads;
  Rig(Shortcut how = Shortcut::FourButtons, uint32_t family = XboxPad) {
    plug(1, family); m.listening(true); m.playing(true); m.drawing(true, how); step(0);
    step(CHORD); step(0); // the game's name comes from the PC
    for (int i = 0; i < 400 && m.look().view.subtitle.empty(); ++i) SDL_Delay(5);
    step(CHORD); step(0); poll();
  }
  ~Rig() { m.drawing(false); m.playing(false); m.listening(false); }
  std::vector<uint32_t> down{0, 0};
  std::vector<uint32_t> families;
  void plug(uint32_t n, uint32_t family) { families.assign(n, family); }
  // What the game gets from the first controller, after so many milliseconds
  uint32_t step(uint32_t buttons, int after = 5, StreamingPadV1 sticks = {}) {
    ms += uint64_t(after);
    down[0] = buttons;
    pads.clear();
    for (size_t i = 0; i < families.size(); ++i) { Pad p; p.device = uint32_t(i) * 2 + 1; p.family = families[i]; if (!i) p.state = sticks; p.state.buttons = down[i]; pads.push_back(p); }
    m.filter(pads, ms);
    return pads[0].state.buttons;
  }
  void tap(uint32_t b) { step(b); step(0); }
  std::vector<StreamingInputReportV1> poll(uint32_t flags = 0) {
    StreamingFocusedEventV1 e{}; e.base.kind = STREAMING_FOCUSED_POLL; e.base.flags = flags;
    std::vector<StreamingInputReportV1> out(16);
    out.resize(size_t(m.input(e, out.data(), 16, ms)));
    return out;
  }
  int action() { const auto all = poll(); return all.size() == 1 && all[0].base.kind == STREAMING_LOCAL_ACTION ? all[0].base.x : -int(all.size()); }
  void open() { step(CHORD); step(0); }
  std::wstring rows() { // "Title / Subtitle: >Row=Value, ..."
    const auto s = m.look();
    if (s.kind != Menu::Shown::Card) return s.kind == Menu::Shown::Notice ? L"notice" : L"";
    std::wstring all = s.view.subtitle + L": ";
    for (size_t i = 0; i < s.view.rows.size(); ++i) {
      const MenuRow &r = s.view.rows[i];
      all += (i ? L", " : L"") + std::wstring(int(i) == s.view.selected ? L">" : L"") + r.label + (r.value.empty() ? L"" : L"=" + r.value) + (r.submenu ? L" ›" : L"") + (r.checked ? L" ✓" : L"");
    }
    return all;
  }
  void go(const wchar_t *label) { // moves to a row and picks it
    for (int i = 0; i < 40; ++i) {
      const auto s = m.look();
      if (s.kind == Menu::Shown::Card && s.view.rows[size_t(s.view.selected)].label == label) { tap(A); return; }
      tap(DOWN);
    }
    std::printf("no row %ls in %ls\n", label, rows().c_str());
    check(false, "has the row");
  }
  bool is(const wchar_t *want, const char *what) { const std::wstring now = rows(); if (now != want) std::printf("got  %s\nwant %s\n", narrow(now).c_str(), narrow(want).c_str()); check(now == want, what); return now == want; }
};
static std::string asked() { const FilePath f = beside("asked.txt"); std::string s = readFile(f); forget(f); return s; }

static void shortcuts() {
  {
    Rig r;
    check(r.step(A) == A && r.step(0) == 0 && r.step(START) == START && r.step(START | BACK) == (START | BACK) && r.step(START | BACK | L1) == (START | BACK | L1) && !r.m.isOpen(), "everything goes to the game until all four are down");
    check(r.step(CHORD) == 0 && r.m.isOpen(), "the four buttons open it, and Tsuki doesn't see them");
    StreamingPadV1 all{}; all.lx = 30000; all.lt = 200;
    check(r.step(0, 5, all) == 0 && !r.pads[0].state.lx && !r.pads[0].state.lt, "sticks and triggers are kept from the game");
    r.step(B); check(!r.m.isOpen() && r.pads[0].state.buttons == 0, "B closes it");
    check(r.step(B) == 0 && r.step(B | X) == X && r.step(X) == X && r.step(B | X) == (B | X), "B stays hidden until it is pressed again");
    r.step(0);
    check(r.step(STATS) == STATS && r.step(STATS) == STATS && r.step(BACK | L1) == 0 && r.step(0) == 0 && r.step(L1) == L1, "the stats buttons reach Tsuki, and nothing of them the game");
    r.step(0); r.step(CHORD); r.step(0); r.step(CHORD); check(!r.m.isOpen(), "the same buttons close it");
  }
  {
    Rig r(Shortcut::StartSelect);
    check(r.step(START) == 0 && !r.m.isOpen() && r.step(START | BACK, 50) == 0 && r.m.isOpen(), "Start+Select opens it unseen");
    r.step(0); r.step(B); r.step(0);
    check(r.step(BACK | START) == 0 && r.m.isOpen(), "also at the same moment");
    r.step(0); r.step(B); r.step(0);
    check(r.step(START) == 0 && r.step(START, 100) == 0 && r.step(START, 30) == START, "Start alone gets to the game a moment later");
    check(r.step(START | BACK) == (START | BACK) && !r.m.isOpen(), "and Select after that too");
    r.step(0);
    check(r.step(START) == 0 && r.step(0) == START && r.step(0, 30) == START && r.step(0, 40) == 0, "a quick tap isn't lost");
    check(r.step(A) == A && r.step(A | START) == (A | START), "nothing is held back while another button is down");
    r.step(0);
    check(r.step(BACK) == 0 && r.step(BACK | X) == (BACK | X), "or when one follows");
  }
  {
    Rig r(Shortcut::HoldSelect);
    check(r.step(BACK) == 0 && r.step(BACK, 700) == 0 && !r.m.isOpen() && r.step(BACK, 60) == 0 && r.m.isOpen(), "holding Select opens it");
    r.step(0); r.step(B); r.step(0);
    check(r.step(BACK) == 0 && r.step(0, 200) == BACK && r.step(0, 70) == 0, "a tap is Select for the game");
    r.step(BACK); r.step(BACK | L1); r.step(BACK | L1 | R1);
    check(r.step(STATS) == STATS && !r.m.isOpen(), "the stats buttons still work");
    r.step(0); check(r.step(CHORD) == 0 && r.m.isOpen(), "and so do the four buttons");
  }
  {
    Rig r(Shortcut::HoldStart);
    check(r.step(START) == 0 && r.step(START, 760) == 0 && r.m.isOpen(), "holding Start opens it");
    r.is(L"Ratchet & \"Clank\": >Disconnect, End Session, Turn On Gamepad Mouse Mode, Press Guide Button, Advanced ›", "with the game's name from the PC");
  }
}

static void pages() {
  Rig r;
  r.open();
  r.tap(UP);
  r.is(L"Ratchet & \"Clank\": Disconnect, End Session, Turn On Gamepad Mouse Mode, Press Guide Button, >Advanced ›", "up from the first row goes to the last");
  check(r.m.look().view.title == L"Tsuki" && !r.m.look().left && !r.m.look().view.align, "the first page is in the middle");
  check(r.m.look().view.hints[0].glyph == L"A" && r.m.look().view.hints[1].glyph == L"B", "Xbox hints");
  r.tap(A);
  r.is(L"Advanced: >Toggle Stream Statistics, Toggle Full Screen, Minimize, Use Mouse Mode for the Desktop", "no settings without the plugins for them");
  r.tap(B);
  r.is(L"Ratchet & \"Clank\": Disconnect, End Session, Turn On Gamepad Mouse Mode, Press Guide Button, >Advanced ›", "back remembers the row");
  r.tap(A); r.poll(STREAMING_ABSOLUTE_POINTER); r.tap(B); r.tap(A);
  r.is(L"Advanced: >Toggle Stream Statistics, Toggle Full Screen, Minimize, Use Mouse Mode for Games", "knows the mouse mode");
  r.go(L"Toggle Stream Statistics");
  check(!r.m.isOpen() && r.action() == STREAMING_LOCAL_STATS && r.action() == 0, "stats, once");
  const struct { const wchar_t *row; int action; } simple[] = {{L"Toggle Full Screen", STREAMING_LOCAL_FULLSCREEN}, {L"Minimize", STREAMING_LOCAL_MINIMIZE}, {L"Use Mouse Mode for the Desktop", STREAMING_LOCAL_MOUSE_MODE}};
  for (auto &s : simple) { r.open(); r.go(L"Advanced"); r.go(s.row); check(r.action() == s.action, "does what it says"); }
  r.open(); r.go(L"Press Guide Button");
  check(r.step(A) == GUIDE && r.step(X, 200) == GUIDE && r.step(X, 200) == X && r.step(0) == 0, "Guide for a moment, and nothing else with it");
  r.open(); r.go(L"Disconnect");
  check(r.m.presses(ms) == CHORD && r.m.presses(ms) == 0 && r.action() == STREAMING_LOCAL_DISCONNECT, "disconnects through the controller and the window");

  // Two controllers of different kinds
  r.families = {XboxPad, PlayStationPad};
  r.open();
  r.down[1] = DOWN; r.step(0); r.down[1] = 0; r.step(0);
  check(r.m.look().view.hints[0].glyph == L"✕" && r.m.look().view.selected == 1, "the other controller takes over, with its own hints");
  r.down[1] = B; r.step(0); r.down[1] = 0; r.step(0);
  check(!r.m.isOpen(), "and closes it");
  r.families = {NintendoPad}; r.open();
  check(r.m.look().view.hints[0].glyph == L"A" && r.m.look().view.hints[0].color == 0xffe6e8ee, "Nintendo hints");
  // Holding a direction
  r.tap(DOWN); r.tap(UP);
  r.step(DOWN); r.step(DOWN, 390); check(r.m.look().view.selected == 1, "one step at first");
  r.step(DOWN, 20); r.step(DOWN, 60); r.step(DOWN, 70); check(r.m.look().view.selected == 3, "then it repeats");
  r.step(0);
  StreamingPadV1 stick{}; stick.ly = 20000; r.step(0, 5, stick); r.step(0); check(r.m.look().view.selected == 2, "the stick works too");
}

static void keyboard() {
  Rig r;
  auto send = [&](uint32_t kind, uint32_t code, uint32_t flags = STREAMING_INPUT_LAYER, int x = 0, int y = 0, int dy = 0) {
    StreamingFocusedEventV1 e{}; e.base.kind = kind; e.base.code = code; e.base.flags = flags; e.base.x = x; e.base.y = y; e.base.dy = dy; e.base.width = 960; e.base.height = 540;
    StreamingInputReportV1 out[16];
    return r.m.input(e, out, 16, ms);
  };
  enum { KEY_O = 18 };
  r.m.watch(KEY_O, false, false); check(!r.m.isOpen() && send(STREAMING_KEY_DOWN, KEY_O, 0) == STREAMING_DESKTOP_DEFAULT, "O alone is the game's");
  r.m.watch(KEY_O, true, false); check(r.m.isOpen(), "Ctrl+Alt+Shift+O opens it");
  r.m.watch(KEY_O, true, true); check(r.m.isOpen(), "holding it doesn't close it again");
  r.is(L"Ratchet & \"Clank\": >Disconnect, End Session, Press Guide Button, Advanced ›", "mouse mode belongs to a controller");
  check(r.m.look().view.hints[1].glyph == L"Backspace", "keyboard hints");
  check(send(STREAMING_KEY_DOWN, 81) == 0 && r.m.look().view.selected == 1 && send(STREAMING_KEY_DOWN, 22) == 0 && r.m.look().view.selected == 2, "arrows and WASD");
  r.m.watch(82, false, true); check(r.m.look().view.selected == 1, "holding an arrow repeats");
  send(STREAMING_KEY_DOWN, 81); send(STREAMING_KEY_DOWN, 81); send(STREAMING_KEY_DOWN, 40);
  r.is(L"Advanced: >Toggle Stream Statistics, Toggle Full Screen, Minimize, Use Mouse Mode for the Desktop", "Enter opens a page");
  send(STREAMING_KEY_DOWN, 42); check(r.m.isOpen() && r.m.look().view.selected == 3, "Backspace goes back");
  send(STREAMING_KEY_DOWN, 41); check(!r.m.isOpen() && send(STREAMING_KEY_UP, 41) == 0, "Escape closes the first page, and its release goes nowhere");
  // A pointer, with a card of 5 rows at 700,400 in a window of 1920x1080. The window's size in points is half that.
  r.m.watch(KEY_O, true, false);
  r.m.placed({50, 400, 100, 50, 60, 0, 4, 4}, 700, 400, 1920, 1080);
  auto row = [](int i) { return (400 + 100 + 60 * i + 25) / 2; };
  send(STREAMING_MOUSE_MOVE, 0, STREAMING_INPUT_LAYER | STREAMING_ABSOLUTE_POINTER, 400, row(3)); check(r.m.look().view.selected == 3, "the pointer selects");
  send(STREAMING_MOUSE_DOWN, 1, STREAMING_INPUT_LAYER | STREAMING_ABSOLUTE_POINTER, 10, 10); check(r.m.isOpen(), "a click beside the menu does nothing");
  send(STREAMING_MOUSE_WHEEL, 0, STREAMING_INPUT_LAYER, 0, 0, 1); check(r.m.look().view.selected == 2, "the wheel moves");
  send(STREAMING_TOUCH_DOWN, 0, STREAMING_INPUT_LAYER, 400, row(3)); check(r.m.look().view.subtitle == L"Advanced", "touch picks");
  send(STREAMING_MOUSE_DOWN, 3, STREAMING_INPUT_LAYER | STREAMING_ABSOLUTE_POINTER, 400, row(1)); check(r.m.look().view.subtitle != L"Advanced" && r.m.isOpen(), "a right click goes back");
  send(STREAMING_MOUSE_MOVE, 0, STREAMING_INPUT_LAYER, 0, 0, -30); send(STREAMING_MOUSE_MOVE, 0, STREAMING_INPUT_LAYER, 0, 0, -30); check(r.m.look().view.selected == 2, "without a pointer, pushing the mouse moves");
}

static void pointing() {
  Rig r;
  r.open(); r.go(L"Turn On Gamepad Mouse Mode");
  r.is(L"notice", "says that mouse mode is on");
  StreamingPadV1 s{}; s.lx = 32767;
  int x = 0, y = 0;
  for (int i = 0; i < 20; ++i) { check(r.step(0, 5, s) == 0 && !r.pads[0].state.lx, "the game gets nothing"); for (auto &o : r.poll()) if (o.base.kind == STREAMING_SEND_RELATIVE) { x += o.base.x; y += o.base.y; } }
  if (x < 122 || x > 125) std::printf("moved %d, %d\n", x, y);
  check(x >= 122 && x <= 125 && y == 0, "the stick moves the mouse at the fork's speed, in small steps");
  s = {}; s.ry = 16000; r.step(0, 50, s); auto out = r.poll();
  check(out.size() == 1 && out[0].base.y == -5, "slower near the middle, and up is up");
  r.step(A); out = r.poll(); check(out.size() == 1 && out[0].base.kind == STREAMING_SEND_BUTTON && out[0].base.x == 1 && out[0].base.y == 1, "A is the left button");
  r.step(0); out = r.poll(); check(out.size() == 1 && out[0].base.x == 1 && out[0].base.y == 0, "until it is let go");
  r.step(B | X | L1 | R1); check(r.poll().size() == 4, "the others too"); r.step(0); r.poll();
  r.step(UP); r.step(UP); r.step(0); r.step(RIGHT); r.step(0); out = r.poll();
  check(out.size() == 2 && out[0].base.kind == STREAMING_SEND_SCROLL && out[0].base.y == 1 && out[1].base.x == 1, "the D-pad scrolls");
  r.step(A); r.poll(); r.step(A | CHORD); out = r.poll(); check(r.m.isOpen() && out.size() == 1 && out[0].base.y == 0, "opening the menu lets go of the button");
  r.step(0);
  r.is(L"Ratchet & \"Clank\": >Disconnect, End Session, Turn Off Gamepad Mouse Mode, Press Guide Button, Advanced ›", "the menu turns it off");
  r.tap(B);
  check(r.step(STATS) == STATS, "stats still work"); r.step(0);
  r.step(START); r.step(START, 690); check(r.step(START, 20) == 0 && r.step(0, 50) == 0, "holding Start"); r.is(L"", "turns it off");
  check(r.step(START) == START && r.step(START, 690) == START && r.step(START, 20) == 0, "the game loses Start just before Tsuki would switch"); r.step(0, 100);
  r.is(L"notice", "and holding it turns it on");
  r.families.clear(); r.down.assign(1, 0); r.pads.clear(); r.m.filter(r.pads, ms); r.is(L"", "gone with the controller");
  r.families = {XboxPad};
  check(r.step(START) == START && r.step(0, 300) == 0, "a short press is only Start"); r.is(L"", "and changes nothing");
}

struct Fake {
  void *dll;
  explicit Fake(const char *id) : dll(SDL_LoadObject(utf8(beside((std::string("fakes/") + id).c_str())).c_str())) { check(dll, "the stand-in loads"); }
  ~Fake() { load(nullptr); SDL_UnloadObject(dll); }
  void load(const StreamingSettingV1 *s) { reinterpret_cast<void (*)(const StreamingSettingV1 *)>(SDL_LoadFunction(dll, "fake_load"))(s); }
  void state(uint32_t s) { reinterpret_cast<void (*)(uint32_t)>(SDL_LoadFunction(dll, "fake_state"))(s); }
};
#ifdef _WIN32
static const char *const SCALER = "core.video-draw.xanderfrangos.scaler.dll", *const TIMESTAMP = "core.vrr.xanderfrangos.timestamp.dll";
#else
static const char *const SCALER = "core.video-draw.xanderfrangos.scaler.so", *const TIMESTAMP = "core.vrr.xanderfrangos.timestamp.so";
#endif
static const StreamingSettingV1 SCALER_SETTINGS[] = {{"upscaler", "FSR1"}, {"dithering", "Off"}, {"debanding", "Off"}, {"fsr1_sharpness", "20"}, {"mako_sharpness", "80"}, {"ls1_sharpness", "0"}, {nullptr, nullptr}};
static const StreamingSettingV1 TIMESTAMP_SETTINGS[] = {{"pacing", "true"}, {nullptr, nullptr}};

static void settings() {
  Fake scaler(SCALER), timestamp(TIMESTAMP);
  scaler.load(SCALER_SETTINGS); timestamp.load(TIMESTAMP_SETTINGS);
  asked();
  {
    Rig r;
    auto page = [&] { if (r.m.isOpen()) for (int i = 0; i < 4; ++i) r.tap(B); r.open(); r.go(L"Advanced"); r.go(L"Change Settings"); };
    scaler.state(1 | 8); timestamp.state(1); page();
    r.is(L"Change Settings: >Timestamp pacing=On, FSR1 upscaling=On, FSR1 sharpening=20 ›, LS1 upscaling=Off, MAKO Scaler upscaling=Off, Dither video=Off ›, Reduce banding=Off ›", "an enlarged picture");
    check(r.m.look().left && r.m.look().view.align && r.m.look().view.footnote == L"Changes apply now and are saved for later streams.", "at the side");
    r.go(L"Timestamp pacing"); r.is(L"Change Settings: >Timestamp pacing=Off, FSR1 upscaling=On, FSR1 sharpening=20 ›, LS1 upscaling=Off, MAKO Scaler upscaling=Off, Dither video=Off ›, Reduce banding=Off ›", "toggles in place");
    r.go(L"MAKO Scaler upscaling"); r.is(L"Change Settings: Timestamp pacing=Off, FSR1 upscaling=Off, LS1 upscaling=Off, MAKO Scaler upscaling=On, >MAKO sharpening=80 ›, Dither video=Off ›, Reduce banding=Off ›", "one upscaler at a time");
    r.tap(A); r.is(L"MAKO sharpening: 0, 10, 20, 30, 40, 50, 60, 70, >80=Default ✓, 90, 100", "opens on the value in use");
    check(r.m.look().view.first == 1 && r.m.look().view.most == 8, "scrolled to it");
    r.tap(DOWN); r.tap(DOWN); check(r.m.look().view.first == 3, "the list scrolls along"); r.tap(DOWN); check(r.m.look().view.first == 0 && r.m.look().view.selected == 0, "and around");
    r.go(L"40"); check(r.m.look().view.subtitle == L"Change Settings", "picking goes back"); check(r.rows().find(L"MAKO sharpening=40") != std::wstring::npos, "and shows the new value");
    r.go(L"Dither video"); r.is(L"Dither video: >Off ✓, Fast, Balanced", "dithering"); r.go(L"Balanced");
    r.go(L"Reduce banding"); r.is(L"Reduce banding: >Off ✓, Grain Only, Light, Medium, Strong", "banding"); r.tap(B);
    r.go(L"LS1 upscaling"); r.go(L"LS1 sharpening"); r.is(L"LS1 sharpening: >0 ✓, 25, 50, 75, 100", "LS1 in five steps"); r.tap(B);
    scaler.state(0); page(); r.is(L"Change Settings: >Timestamp pacing=Off, LS1 upscaling=On, LS1 sharpening=0 ›, Dither video=Balanced ›, Reduce banding=Off ›", "a picture that isn't enlarged. What is on can still be turned off");
    r.go(L"LS1 upscaling"); check(r.rows().find(L"LS1") == std::wstring::npos, "then it goes away");
    scaler.state(1 | 4 | 8); page(); check(r.rows().find(L"LS1") == std::wstring::npos && r.rows().find(L"FSR1 upscaling=Off") != std::wstring::npos, "no LS1 for HDR");
    timestamp.state(0); page(); check(r.rows().find(L"Timestamp") == std::wstring::npos, "no Timestamp Pacing where it can't run");
    scaler.load(nullptr); r.tap(B); r.is(L"Advanced: Toggle Stream Statistics, >Toggle Full Screen, Minimize, Use Mouse Mode for the Desktop", "and no page when nothing is left");
    scaler.load(SCALER_SETTINGS);
    r.go(L"Minimize"); r.poll();
  }
  const std::string all = asked();
  check(all.find("save-settings core.video-draw.xanderfrangos.scaler {\"temporal\":true,\"upscaler\":\"Off\"}") != std::string::npos || all.find("\"dithering\":\"Balanced\"") != std::string::npos, "saves next to what was saved before");
  check(all.find("core.vrr") == std::string::npos && all.find("quit") == std::string::npos, "leaves the rest alone");
  std::printf("%s", all.c_str());
}

// What could not be saved goes along with the next change, but never over a newer one
static void notSaved() {
  const FilePath refuse = beside("refuse.txt");
  const char *const page = "core.video-draw.xanderfrangos.scaler";
  const auto until = [](auto done) { for (int i = 0; i < 2000 && !done(); ++i) SDL_Delay(5); return done(); };
  std::atomic<int> failures{0};
  asked();
  Background b;
  b.failed = [&](const std::string &) { ++failures; };
  check(writeFile(refuse, "1"), "Tsuki refuses for now");
  b.save(page, "upscaler", "Off");
  check(until([&] { return readFile(beside("asked.txt")).find("save-settings") != std::string::npos; }) && !failures, "it is tried");
  b.save(page, "upscaler", "MAKO");
  check(until([&] { return failures == 1; }), "and fails"); forget(refuse);
  b.finish();
  check(asked().find("{\"temporal\":true,\"upscaler\":\"MAKO\"}\n") != std::string::npos && failures == 1, "the one that came meanwhile is saved");
  b.save(page, "dithering", "Fast"); b.finish();
  check(asked().find("{\"dithering\":\"Fast\",\"temporal\":true}\n") != std::string::npos, "and the old one never comes back");
  writeFile(refuse, "1"); b.save(page, "upscaler", "Off");
  check(until([&] { return failures == 2; }), "fails again"); forget(refuse); asked();
  b.save(page, "dithering", "Fast"); b.finish();
  check(asked().find("{\"dithering\":\"Fast\",\"temporal\":true,\"upscaler\":\"Off\"}\n") != std::string::npos, "without a newer one, it is saved with the next");
}

// Picture Effects for the Sandbox without the sandbox, and what could not be saved
static void nextStream() {
  void *dll = SDL_LoadObject(PICTURE_PLUGIN);
  check(dll, "the plugin loads");
  if (!dll) return;
  const auto *table = reinterpret_cast<const StreamingDrawPlanV1 *>(reinterpret_cast<const StreamingMediaV1 *(*)()>(SDL_LoadFunction(dll, "streaming_get_media_v1"))());
  const StreamingSettingV1 settings[] = {{"sharp", "true"}, {"debanding", "Off"}, {"dithering", "Light"}, {nullptr, nullptr}};
  StreamingDrawOpenV1 info{}; info.base.size = sizeof info; info.base.settings = settings; info.backend = STREAMING_DRAW_PLANNING;
  void *effects = table->draw.base.open(&info.base);
  const auto note = [](Rig &r, const wchar_t *want) { for (int i = 0; i < 400 && r.m.look().view.note != want; ++i) SDL_Delay(10); return r.m.look().view.note == want; };
  {
    Rig r; r.open(); r.go(L"Advanced"); r.go(L"Change Settings");
    r.is(L"Change Settings: >Sharper upscaling=On, Dither video=Light ›, Reduce banding=Off ›", "picture effects, with what is saved");
    check(r.m.look().view.footnote.find(L"with the next stream") != std::wstring::npos, "which only change then");
    r.go(L"Dither video"); r.is(L"Dither video: Off, >Light ✓, Normal", "the choices it has"); r.go(L"Normal");
    check(r.rows().find(L"Dither video=Normal") != std::wstring::npos && r.m.look().view.note == L"Takes effect with the next stream.", "says so");
    StreamingEffectPlanV1 plan{}; plan.size = sizeof plan;
    check(table->plan(effects, &plan) == 0 && plan.dither == 1, "the picture stays as it is");
    check(note(r, L"This could not be saved."), "Tsuki doesn't know the plugin here");
    r.go(L"Sharper upscaling"); check(r.rows().find(L"Sharper upscaling=Off") != std::wstring::npos && r.m.look().view.note == L"Takes effect with the next stream.", "another try");
  }
  table->draw.base.close(effects);
  { Rig r; r.open(); r.go(L"Advanced"); check(r.rows().find(L"Change Settings") == std::wstring::npos, "nothing without a stream"); }
  SDL_UnloadObject(dll);
  Fake timestamp(TIMESTAMP);
  const StreamingSettingV1 timing[] = {{"pacing", "true"}, {"smoothing", "Light"}, {nullptr, nullptr}};
  timestamp.load(timing); timestamp.state(1);
  Rig r; r.open(); r.go(L"Advanced"); r.go(L"Change Settings");
  r.is(L"Change Settings: >Timestamp pacing=On, Timestamp smoothing=Light ›", "how much Timestamp Pacing smooths");
  r.go(L"Timestamp smoothing"); r.is(L"Timestamp smoothing: Off, >Light=Default ✓, Standard", "its choices"); r.go(L"Standard");
  check(r.rows().find(L"Timestamp smoothing=Standard") != std::wstring::npos && r.m.look().view.note.empty(), "changes at once");
  check(note(r, L"Applied for this stream only. It could not be saved."), "but isn't saved");
  r.go(L"Timestamp pacing"); check(r.m.look().view.note.empty(), "gone with the next change"); r.is(L"Change Settings: >Timestamp pacing=Off", "nothing to smooth while it is off");
  r.tap(B); r.tap(B); r.tap(B); check(!r.m.isOpen(), "closed");
  SDL_Delay(1500); r.open(); check(r.m.look().view.note == L"Applied for this stream only. It could not be saved.", "bad news waits for the next time");
  r.tap(B); r.open(); check(r.m.look().view.note.empty(), "once");
}

static void gamepadUi() {
  const FilePath file = beside("answer.json");
  forget(file);
  auto note = [&](const char *app) {
    const std::string s = std::string("{\"app\":\"") + app + "\",\"name\":\"Hades II\",\"launch\":\"a1\",\"answer\":" + Json::quote(utf8(file)) + ",\"default_bitrate\":40000,\"vrr_possible\":true}";
    SDL_setenv("TSUKI_GAMEPAD_UI_STREAM", s.c_str(), 1);
  };
  note("41");
  { Rig r; r.open(); r.go(L"Advanced"); check(r.rows().find(L"Change Settings") == std::wstring::npos, "a note about another stream is ignored"); }
  note("42");
  Fake timestamp(TIMESTAMP); timestamp.load(TIMESTAMP_SETTINGS); timestamp.state(1);
  asked();
  {
    Rig r; r.open();
    r.is(L"Hades II: >Disconnect, End Session, Turn On Gamepad Mouse Mode, Press Guide Button, Advanced ›", "the name at once");
    r.go(L"Advanced"); r.go(L"Change Settings");
    r.is(L"Change Settings: >V-Sync=On, Timestamp ›, Bitrate=80 Mbps ›", "what needs a new connection");
    r.tap(A); r.is(L"V-Sync: >V-Sync=On, VRR=Off, Timestamp pacing=On", "the V-Sync page");
    r.go(L"Timestamp pacing"); check(r.m.isOpen() && readFile(file).empty(), "Timestamp Pacing changes at once"); r.tap(B);
    r.go(L"Bitrate"); r.is(L"Bitrate: 10 Mbps, 20 Mbps, 30 Mbps, 40 Mbps=Default, 60 Mbps, >80 Mbps ✓, 120 Mbps", "bitrates around the default");
    r.go(L"80 Mbps"); check(r.m.isOpen() && readFile(file).empty(), "the same one changes nothing");
    r.go(L"Bitrate"); r.go(L"60 Mbps"); check(!r.m.isOpen() && readFile(file) == "{\"bitrate\":60000,\"launch\":\"a1\"}" && r.action() == STREAMING_LOCAL_DISCONNECT, "another one is left for the Gamepad UI, and the stream ends");
  }
  { Rig r; r.open(); r.go(L"Advanced"); r.go(L"Change Settings"); r.tap(A); r.go(L"VRR"); check(readFile(file) == "{\"vrr\":true,\"launch\":\"a1\"}", "VRR"); }
  { Rig r; r.open(); r.go(L"Advanced"); r.go(L"Change Settings"); r.tap(A); r.tap(A); check(readFile(file) == "{\"vsync\":false,\"launch\":\"a1\"}", "V-Sync"); }
  check(asked().find("quit") == std::string::npos, "the game keeps running");
  { Rig r; r.open(); r.go(L"End Session"); check(r.action() == STREAMING_LOCAL_DISCONNECT && asked().find("quit") == std::string::npos, "End Session disconnects first"); }
  check(asked() == "quit 10.0.0.5\n", "and then ends the game on the PC");
  forget(file);
  SDL_setenv("TSUKI_GAMEPAD_UI_STREAM", "{}", 1);
}

// In Tsuki's sandbox, where the controllers are elsewhere and Tsuki does what the menu can't
struct Sandbox {
  Menu m;
  uint64_t now = 1000;
  StreamingProposalV1 q{};
  uint8_t out[1024];
  std::string profile = R"("profile":{"kbps":0,"vsync":true,"vrr":false})", fields;
  Sandbox() { SDL_setenv("TSUKI_GAMEPAD_UI_STREAM", "{}", 1); m.viewer().asks = true; m.patience = 0; m.listening(true); m.asking(true); m.drawing(true); }
  ~Sandbox() { m.asking(false); m.drawing(false); m.listening(false); }
  std::string ask() { now += 50000; return m.poll(now, &q, out, sizeof out) == STREAMING_HOOK_VIEWER ? std::string(reinterpret_cast<char *>(out), q.length) : std::string(); }
  void answer(const std::string &s, bool yes = true) { m.answered(q.tag, yes, reinterpret_cast<const uint8_t *>(s.data()), s.size()); }
  void press(const char *what) { // on the controller, which Tsuki passes on with its next answer
    const std::string s = ask();
    if (s != "{\"op\":\"snapshot\"}") std::printf("before %s, asked %s\n", what, s.c_str());
    check(s == "{\"op\":\"snapshot\"}", "looks at the stream");
    answer("{\"version\":1,\"navigation\":[" + std::string(what) + "]," + profile + ",\"fields\":[" + fields + "],\"revision\":2,\"visible\":false}");
  }
  void key(int code) {
    StreamingFocusedEventV1 e{}; e.base.kind = STREAMING_KEY_DOWN; e.base.flags = STREAMING_INPUT_LAYER; e.base.code = code;
    StreamingInputReportV1 r[4]; m.input(e, r, 4, 1);
  }
  std::wstring rows() { std::wstring all; const auto s = m.look(); if (s.kind == Menu::Shown::Card) for (size_t i = 0; i < s.view.rows.size(); ++i) all += (i ? L", " : L"") + std::wstring(int(i) == s.view.selected ? L">" : L"") + s.view.rows[i].label + (s.view.rows[i].value.empty() ? L"" : L"=" + s.view.rows[i].value); return all; }
  void is(const wchar_t *want, const char *what) { const std::wstring got = rows(); if (got != want) std::printf("got  %s\nwant %s\n", narrow(got).c_str(), narrow(want).c_str()); check(got == want, what); }
  void says(const wchar_t *want, const char *what) { const std::wstring got = m.look().view.note; if (got != want) std::printf("says %s\nwant %s\n", narrow(got).c_str(), narrow(want).c_str()); check(got == want, what); }
  int local() { StreamingFocusedEventV1 e{}; e.base.kind = STREAMING_FOCUSED_POLL; StreamingInputReportV1 r[4]; const int n = m.input(e, r, 4, 1); return n == 1 ? r[0].base.x : -n; }
};
static void sandbox() {
  Sandbox t;
  Menu &m = t.m;
  uint64_t &now = t.now;
  std::string &profile = t.profile, &fields = t.fields;
  auto ask = [&] { return t.ask(); };
  auto answer = [&](const std::string &s, bool yes = true) { t.answer(s, yes); };
  auto press = [&](const char *what) { t.press(what); };
  auto rows = [&] { return t.rows(); };
  auto is = [&](const wchar_t *want, const char *what) { t.is(want, what); };
  auto local = [&] { return t.local(); };
  // The command line of this test names a PC. The sandbox's doesn't.
  check(ask() == "{\"op\":\"snapshot\"}" && ask().empty(), "asks for permission once");
  answer("", false);
  check(!m.isOpen() && ask().empty(), "goes on without it");
  now += 2000000;
  press("\"open\"");
  check(m.isOpen() && m.look().view.hints[0].glyph == L"A", "Start+Y opens it, with hints for a controller");
  is(L">Disconnect, End Session, Advanced", "without the rows that need the controllers");
  press("\"down\",\"down\",\"select\"");
  is(L">Toggle Stream Statistics, Change Settings, Toggle Full Screen, Minimize, Use Mouse Mode for the Desktop", "several presses at once, in order");
  press("\"select\"");
  check(!m.isOpen() && ask() == "{\"op\":\"visibility\",\"revision\":2,\"visible\":true}" && local() == 0, "Tsuki shows its stats");
  answer("{\"version\":1,\"revision\":3,\"visible\":true}");
  press("\"open\",\"down\",\"select\"");
  check(!m.isOpen() && ask() == "{\"op\":\"end\"}" && local() == 0, "ending the session is up to Tsuki, which asks first");
  answer("", false); now += 2100000;
  press("\"open\",\"select\"");
  check(!m.isOpen() && local() == STREAMING_LOCAL_DISCONNECT, "disconnecting isn't");
  fields = R"({"handle":4,"contract":"video-pacing/1","key":"pacing","revision":"aa","value":true,"kind":"boolean","min":null,"max":null,"choices":[]},)"
           R"({"handle":5,"contract":"video-draw/1","key":"dithering","revision":"bb","value":"Off","kind":"choice","choices":["Off","Light","Normal"]},)"
           R"({"handle":6,"contract":"video-draw/1","key":"other","revision":"cc","value":1,"kind":"integer","choices":[]})";
  press("\"open\",\"up\",\"select\",\"down\",\"select\"");
  is(L">V-Sync=On, Bitrate=Automatic, Timestamp pacing=On, Dither video=Off", "settings of the stream, and of plugins that offer them");
  check(m.look().view.footnote.find(L"Tsuki asks you before") != std::wstring::npos, "says that Tsuki asks first");
  press("\"down\",\"down\",\"select\"");
  check(ask() == "{\"op\":\"set\",\"handle\":4,\"revision\":\"aa\",\"value\":false}", "a switch");
  is(L"V-Sync=On, Bitrate=Automatic, >Timestamp pacing=On, Dither video=Off", "which keeps its value until Tsuki has saved the new one");
  answer("{\"version\":1,\"saved\":true,\"confirmed_live\":true}");
  fields.replace(fields.find("true"), 4, "false"); press("");
  is(L"V-Sync=On, Bitrate=Automatic, >Timestamp pacing=Off, Dither video=Off", "and then shows the new one");
  now += 2100000;
  press("\"down\",\"select\"");
  is(L">Off, Light, Normal", "a list, as the other plugin has it");
  press("\"down\",\"down\",\"select\"");
  check(ask() == "{\"op\":\"set\",\"handle\":5,\"revision\":\"bb\",\"value\":\"Normal\"}", "one of it");
  answer("", false); now += 2100000;
  press("\"up\",\"up\",\"up\",\"select\"");
  check(ask() == "{\"op\":\"reconnect\",\"patch\":{\"video\":{\"vsync\":false}}}", "V-Sync");
  answer("", false); now += 2100000;
  { // the upscalers, one at a time, each with its sharpness
    const std::string was = fields;
    const auto scaler = [](const char *up) {
      return R"({"handle":7,"contract":"video-draw/1","key":"upscaler","revision":"dd","value":")" + std::string(up) + R"(","kind":"choice","choices":["Off","FSR1","MAKO","LS1"]},)"
             R"({"handle":8,"contract":"video-draw/1","key":"fsr1_sharpness","revision":"dd","value":20,"kind":"integer","min":0,"max":100,"choices":[]},)"
             R"({"handle":9,"contract":"video-draw/1","key":"mako_sharpness","revision":"dd","value":80,"kind":"integer","min":0,"max":100,"choices":[]},)"
             R"({"handle":10,"contract":"video-draw/1","key":"ls1_sharpness","revision":"dd","value":25,"kind":"integer","min":0,"max":100,"choices":[]})";
    };
    fields = scaler("FSR1"); press("");
    is(L">V-Sync=On, Bitrate=Automatic, FSR1 upscaling=On, FSR1 sharpening=20, LS1 upscaling=Off, MAKO Scaler upscaling=Off", "the upscalers, with the sharpness of the one in use");
    press("\"down\",\"down\",\"down\",\"select\"");
    check(rows().find(L"10, >20=Default, 30") != std::wstring::npos, "its sharpness is a list of numbers");
    press("\"down\",\"select\"");
    check(ask() == "{\"op\":\"set\",\"handle\":8,\"revision\":\"dd\",\"value\":30}", "sent as a number");
    answer("", false); now += 2100000;
    press("\"down\",\"select\"");
    check(ask() == "{\"op\":\"set\",\"handle\":7,\"revision\":\"dd\",\"value\":\"LS1\"}", "another upscaler takes its place");
    answer("", false); now += 2100000;
    fields = scaler("LS1"); press("");
    is(L"V-Sync=On, Bitrate=Automatic, FSR1 upscaling=Off, LS1 upscaling=On, >LS1 sharpening=25, MAKO Scaler upscaling=Off", "and brings its own sharpness");
    fields = was; press(""); press("\"up\",\"up\",\"up\"");
  }
  profile = R"("profile":{"kbps":42000,"vsync":false,"vrr":false})";
  press("\"down\",\"select\"");
  check(rows().find(L"Automatic") == std::wstring::npos, "without Automatic, which Tsuki streams at 8 Mbps");
  check(rows().find(L"40 Mbps, >42 Mbps, 50 Mbps") != std::wstring::npos, "the bitrate in use is one of the list");
  press("\"down\",\"select\"");
  check(ask() == "{\"op\":\"reconnect\",\"patch\":{\"video\":{\"kbps\":50000}}}", "bitrate");
  answer("", false);
  press("\"back\",\"back\",\"back\"");
  check(!m.isOpen(), "B goes back and closes it");
  press("\"up\",\"select\""); check(!m.isOpen(), "late presses do nothing");
  check(!ask().empty(), "looks on"); answer("", false);
  m.watch(18, true, false); is(L">Disconnect, End Session, Advanced", "without Tsuki's answers it does what it can. The command line here knows the PC");
  m.watch(18, true, false);
  check(asked().find("quit") == std::string::npos, "ends nothing by itself");
}

// What the menu says about a change, and that it never asks twice
static void feedback() {
  const std::string pacing = R"({"handle":1,"contract":"video-pacing/1","key":"pacing","revision":"aa","value":true,"kind":"boolean","min":null,"max":null,"choices":[]},)",
                    smoothing = R"({"handle":2,"contract":"video-pacing/1","key":"smoothing","revision":"ab","value":"Light","kind":"choice","choices":["Off","Light","Standard"]})";
  enum { ENTER = 40, ESCAPE = 41 };
  Sandbox t;
  const auto settled = [&](const std::string &reply, bool yes, const wchar_t *want, const char *what) { t.answer(reply, yes); t.press(""); t.says(want, what); t.now += 2100000; };
  t.fields = pacing + smoothing;
  t.press("");
  t.press("\"open\",\"up\",\"select\",\"down\",\"select\",\"down\",\"down\"");
  t.is(L"V-Sync=On, Bitrate=Automatic, >Timestamp pacing=On, Timestamp smoothing=Light", "Timestamp Pacing and how much it smooths");
  check(t.m.look().view.footnote.find(L"Start+Select+X") != std::wstring::npos, "where VRR is");
  t.m.patience = 100000; t.press("\"select\"");
  t.says(L"", "says nothing in the first moment, as Tsuki may answer at once"); check(!t.m.look().view.away, "and keeps the hints");
  t.m.patience = 0;
  t.says(L"Waiting for Tsuki...", "waits"); check(t.m.look().view.away && !t.m.look().view.hints.empty(), "no hints for a controller, which Tsuki has now, but their room stays");
  check(t.ask() == "{\"op\":\"set\",\"handle\":1,\"revision\":\"aa\",\"value\":false}", "asks");
  t.key(ENTER); t.says(L"Waiting for Tsuki...", "a second press changes nothing"); check(!t.m.look().view.away, "a keyboard still works");
  settled("{\"version\":1,\"saved\":true,\"confirmed_live\":true}", true, L"Applied and saved.", "done");
  check(t.ask() == "{\"op\":\"snapshot\"}", "the second press wasn't kept for later"); t.answer("", false); t.now += 2000000;
  // without an answer about the stream, a menu that was opened with a controller is gone, and can be opened again
  t.key(ESCAPE); t.press(""); while (t.m.isOpen()) t.key(ESCAPE);
  const char *const again = "\"open\",\"up\",\"select\",\"down\",\"select\",\"down\",\"down\",\"down\"";
  t.press(again); t.says(L"", "starts over");
  t.press("\"select\",\"down\",\"select\""); check(t.ask() == "{\"op\":\"set\",\"handle\":2,\"revision\":\"ab\",\"value\":\"Standard\"}", "smoothing");
  settled("{\"version\":1,\"saved\":true,\"confirmed_live\":false}", true, L"Saved. May take effect next stream.", "saved, but maybe not in use yet");
  t.press("\"select\",\"down\",\"select\""); check(t.ask().find("\"set\"") != std::string::npos, "once more");
  settled("", false, L"Not changed.", "declined, or something else changed meanwhile");
  t.press("\"select\""); t.says(L"", "until something else happens"); t.press("\"down\",\"select\""); t.ask(); t.now += 29000000;
  settled("", false, L"Couldn't confirm the change. Look at its value before you try again.", "nobody answered in time");
  t.press("\"select\",\"down\",\"select\""); t.ask(); t.now += 35000000; // no answer at all
  t.press(""); t.says(L"Couldn't confirm the change. Look at its value before you try again.", "and says so");
  t.press("\"up\",\"up\",\"up\",\"select\""); check(t.ask().find("reconnect") != std::string::npos, "V-Sync"); t.says(L"Waiting for Tsuki...", "waits");
  settled("{\"version\":1,\"accepted\":true}", true, L"Reconnecting to this game...", "the stream is about to end");
  t.press("\"select\""); t.says(L"Reconnecting to this game...", "nothing else is asked for then"); t.press("");
  t.now += 8000000; t.press("\"select\""); check(t.ask().find("reconnect") != std::string::npos, "unless it goes on after all");
  t.key(ESCAPE); t.key(ESCAPE); t.key(ESCAPE); check(!t.m.isOpen(), "a keyboard can close it while Tsuki asks");
  t.answer("", false); t.press(""); t.now += 2100000; t.press("\"open\""); t.says(L"The last change was not made.", "bad news waits for the next time");
  t.press("\"down\",\"select\""); check(!t.m.isOpen() && t.ask() == "{\"op\":\"end\"}", "ending the session closes it");
  t.answer("", false); t.press("\"open\""); t.says(L"", "the user knows that they said no");
  t.press("\"back\"");
  // a fast change is held back for a moment, and only one
  t.now += 2100000; t.press(again); t.press("\"select\",\"down\",\"select\""); t.ask(); t.answer("{\"version\":1,\"saved\":true,\"confirmed_live\":true}");
  t.press("\"up\",\"select\",\"select\""); t.press(""); t.says(L"Waiting for Tsuki...", "two changes right after each other"); t.now += 2100000;
  check(t.ask().find("\"handle\":1") != std::string::npos, "the second follows"); t.answer("", false); t.press(""); t.now += 2100000; t.press(""); t.says(L"Not changed.", "and no third");
  // permission withdrawn
  t.press("\"down\",\"select\""); t.is(L"Off, >Light, Standard", "a list");
  t.key(99); t.ask(); t.answer("", false); // a key, so that the menu stays
  t.is(L"Toggle Stream Statistics, >Toggle Full Screen, Minimize, Use Mouse Mode for the Desktop", "without Tsuki's answers, the list and the settings are gone");
  t.key(ESCAPE); t.key(ESCAPE); t.now += 2000000; t.press(""); t.press("\"open\""); check(t.m.isOpen(), "a controller opens it");
  t.ask(); t.answer("", false); check(!t.m.isOpen(), "and nothing could close it then, so it goes away");
  // only what is clear
  t.now += 2000000; t.fields = pacing + pacing + smoothing; t.press(""); t.press("\"open\",\"up\",\"select\",\"down\",\"select\"");
  t.is(L">V-Sync=On, Bitrate=Automatic", "nothing that two plugins have");
  t.fields = R"({"handle":3,"contract":"video-draw/1","key":"upscaler","revision":"b","value":"FSR1","kind":"choice","choices":["Off","FSR1"]},{"handle":4,"contract":"video-draw/1","key":"fsr1_sharpness","revision":"c","value":30,"kind":"integer","min":20,"max":50,"choices":[]})";
  t.press(""); t.is(L">V-Sync=On, Bitrate=Automatic, FSR1 upscaling=On, FSR1 sharpening=30", "only upscalers there are");
  t.press("\"up\",\"select\""); t.is(L"20=Default, >30, 40, 50", "and only what fits");
}

static void shortcutsInTheSandbox() {
  Knock k; k.on = true;
  uint64_t t = 1000;
  auto give = [&](uint32_t buttons, int after, uint32_t device = 1) { t += uint64_t(after); StreamingPadV1 p{}; p.buttons = buttons; p.lx = 9000; k.look(p, device, t); return p; };
  check(give(CHORD, 0).buttons == CHORD && give(0, 5).buttons == 0, "what is held at the start doesn't count");
  check(give(START | BACK, 5).buttons == (START | BACK), "nothing changes until all four are down");
  StreamingPadV1 p = give(CHORD, 5);
  check(p.buttons == (START | Y) && !p.lx, "then Tsuki gets Start+Y and nothing else");
  check(give(CHORD, 70).buttons == (START | Y) && give(CHORD, 20).buttons == 0 && give(START, 20).buttons == 0 && give(START | A, 20).buttons == A && give(0, 20).buttons == 0, "for a moment, and the four stay hidden until they are let go");
  check(give(START, 20).buttons == START && give(0, 20).buttons == 0, "after that they are the game's again");
  give(CHORD, 5); check(give(CHORD, 1400).buttons == 0 && give(CHORD, 110).buttons == CHORD, "holding them disconnects");
  give(0, 5); give(0, 5); check(give(START | Y, 5).buttons == (START | Y) && give(START | Y, 200).buttons == (START | Y), "Start+Y itself stays as it is");
  give(0, 5); check(give(CHORD, 5, 2).buttons == CHORD, "another controller starts over");
  k = {}; k.on = true; k.how = Shortcut::HoldSelect; give(0, 5);
  check(give(BACK, 5).buttons == 0 && give(BACK, 760).buttons == (START | Y) && give(BACK, 100).buttons == 0 && give(0, 5).buttons == 0, "another shortcut");
  check(give(BACK, 5).buttons == 0 && give(0, 100).buttons == BACK, "whose tap is still the game's");
  k = {}; k.on = true; t = 0; give(0, 0); check(give(CHORD, 0).buttons == (START | Y), "also in the first moment");
  k = {}; give(0, 5); check(give(CHORD, 5).buttons == CHORD, "and nothing without the sandbox");
}

int main() {
  SDL_SetMainReady();
#ifdef _WIN32
  SetConsoleOutputCP(CP_UTF8);
#endif
  asked();
  shortcuts(); pages(); keyboard(); pointing(); settings(); notSaved(); nextStream(); gamepadUi(); sandbox(); feedback(); shortcutsInTheSandbox();
  { // changed settings while the plugin page saved something else, and strings with quotes
    const Json j = Json::parse(R"({"a":[1,-2.5,true,null,"x\"\\\u00e9\ud83d\ude00"],"b":{}})");
    check(j["a"].members.size() == 5 && j["a"].members[4].second.text == "x\"\\\xc3\xa9\xf0\x9f\x98\x80" && Json::parse(Json::quote("a\"\n\\")).text == "a\"\n\\" && !Json::parse("{\"a\":1") && !Json::parse("[1,]x"), "reads JSON");
    StreamArgs a; a.take({"stream", "h:1", "9", "--pad=1,0,1,0", "--presentation=borderless,0,0", "--vrr=1,2", "--bitrate=5000", "--stats"});
    check(a.address == "h:1" && a.app == "9" && a.swapFaces && a.background && !a.padMouse && !a.vsync && a.vrr && a.bitrate == 5000 && a.stats && !a.vrrHistory, "reads the command line");
    StreamArgs on, off, ms; ms.take({"--vrr=1,8ms,9950,60,750,1"}); on.take({"--vrr=1,1000,9950,120,500,1"}); off.take({"--vrr=0,1000,9950,120,500,1"});
    check(on.vrrHistory == 120 && on.vrrTolerance == 500 && !off.vrr && !off.vrrHistory && !off.vrrTolerance && ms.vrr && ms.vrrHistory == 60 && ms.vrrTolerance == 750, "reads the VRR settings");
  }
  return finish("menu pages");
}
