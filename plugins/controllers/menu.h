// The in-stream menu: opened by a controller or the keyboard, drawn over the
// stream, and in between the controllers and the game while it is open. Its
// pages and behavior are the fork's (session.cpp and gamepad.cpp there).
#pragma once
#include <SDL.h>
#include <functional>
#include <mutex>
#include "background.h"
#include "hands.h"
#include "pages.h"
#include "shared_files.h"
#include "viewer.h"

class Menu {
public:
  Menu() {
    background.failed = [this](const std::string &page) {
      hold h(lock);
      say(page == PICTURE_PAGE ? L"This could not be saved." : L"Applied for this stream only. It could not be saved.", true);
    };
  }
  ~Menu() { background.finish(); } // while there still is a note to write it in
  // The halves say when they run. Without the picture there is no menu, and the
  // buttons that open it disconnect, as they do in Tsuki.
  void drawing(bool on, Shortcut how = Shortcut::FourButtons) {
    hold h(lock);
    canDraw = on; shortcut = how;
    if (on) { rows = {}; note.clear(); rows.stream = StreamArgs::read(); game = wide(rows.stream.name); findName(); } else shut();
    ended(h, on);
  }
  void listening(bool on) { hold h(lock); canAct = on; actions = 0; mouse.drop(); ended(h, on); }
  void playing(bool on) { hold h(lock); hasPads = on; hands.clear(); leaving = closed = false; guideUntil = 0; ended(h, on); }
  bool isOpen() { hold h(lock); return open; }
  // Called after every change, with our lock held
  void tell(std::function<void()> who) { hold h(lock); onChange = std::move(who); }

  // In Tsuki's sandbox, the controller half is in another process. Tsuki then opens the
  // menu for Start+Y, passes on what is pressed in it, and does what it is asked.
  void asking(bool on) { hold h(lock); tsuki.restart(); askedTsukiAt = 0; if (rows.take({}) && on) rebuild(); }
  Viewer &viewer() { return tsuki; } // for the tests
  uint64_t patience = 300;           // in milliseconds, before it says that it waits for Tsuki. Newer versions answer at once
  int32_t poll(uint64_t nowUs, StreamingProposalV1 *proposal, uint8_t *out, uint32_t capacity) {
    hold h(lock);
    const int32_t what = tsuki.poll(nowUs, proposal, out, capacity);
    heard();
    return what;
  }
  void answered(uint32_t tag, bool accepted, const uint8_t *data, size_t size) {
    hold h(lock);
    const Json reply = tsuki.result(tag, accepted, data, size);
    if (!reply && tsuki.allowed) return;
    const bool had = rows.remote, differs = rows.take(reply);
    if (had && !reply && opener == NAVIGATOR) shut(); // the controller can't reach it any more
    heard();
    if (differs && open) rebuild();
    for (const auto &one : reply["navigation"].members) {
      const std::string &what = one.second.text;
      if (what == "open") {
        if (!canDraw || open) continue;
        Pad someone; someone.device = NAVIGATOR; // Tsuki doesn't say what kind it is
        show(&someone);
        continue;
      }
      if (!open) break;
      if (opener != NAVIGATOR) { opener = NAVIGATOR; family = UnknownPad; changed(); }
      if (what == "up" || what == "down") move(what == "up" ? -1 : 1);
      else if (what == "select") pick(SDL_GetTicks64());
      else if (what == "back") back();
    }
  }

  // Takes the menu's input out of what the controllers sent.
  void filter(std::vector<Pad> &pads, uint64_t ms) {
    hold h(lock);
    count = int(pads.size());
    for (auto it = hands.begin(); it != hands.end();) { // gone controllers
      if (std::any_of(pads.begin(), pads.end(), [&](const Pad &p) { return p.device == it->first; })) { ++it; continue; }
      if (it->second.mouse) { mouse.letGo(it->second); changed(); }
      it = hands.erase(it);
    }
    const StreamArgs &s = rows.stream;
    // A look before the first press, so that nothing held at the start counts
    for (Pad &pad : pads) {
      Hand &hand = hands[pad.device];
      const uint32_t now = pad.state.buttons, pressed = now & ~hand.before;
      hand.hidden &= now;
      if (open) steer(hand, pad, pressed, ms);
      else if (canDraw && hand.opens(now, shortcut, ms)) show(&pad);
      else holdStart(hand, now, pressed, ms);
      hand.before = now;
    }
    for (Pad &pad : pads) {
      Hand &hand = hands[pad.device];
      const uint32_t now = pad.state.buttons;
      if (open || closed) { // what was pressed for the menu stays hidden until it is let go
        hand.hidden |= now; hand.held = hand.tap = 0; hand.startAt = 0;
        if (open) { mouse.letGo(hand); pad.state = StreamingPadV1{}; continue; }
      }
      const uint32_t buttons = hand.visible(now);
      // Guide is pressed alone, or the PC could take it for a combination.
      if (ms < guideUntil && (pad.device == guideFor || !guideFor)) { pad.state = StreamingPadV1{}; pad.state.buttons = GUIDE; if (!guideFor) guideFor = pad.device; continue; }
      if (hand.mouse) {
        mouse.drive(hand, pad.state, s.swapFaces ? swapped(buttons) : buttons, ms);
        pad.state = StreamingPadV1{};
      } else pad.state.buttons = buttons;
      // Tsuki shows its stats on these four, and keeps them from the game. The
      // game doesn't get what is left of them either.
      if ((buttons & STATS) == STATS) { pad.state = StreamingPadV1{}; pad.state.buttons = STATS; hand.stats = true; mouse.letGo(hand); }
      else if (hand.stats) { hand.stats = false; hand.hidden |= now; pad.state.buttons = 0; }
    }
    closed = false;
    if (canAct && ms > askedAt + 500) mouse.drop();
  }
  // The buttons the menu presses for player one
  uint32_t presses(uint64_t) {
    hold h(lock);
    const uint32_t extra = leaving ? uint32_t(CHORD) : 0;
    leaving = false; // Tsuki remembers it from a single read
    return extra;
  }

  // Tsuki's window input. Returns the number of reports, or STREAMING_DESKTOP_DEFAULT
  // for whatever isn't meant for the menu.
  int32_t input(const StreamingFocusedEventV1 &event, StreamingInputReportV1 *out, uint32_t capacity, uint64_t ms) {
    hold h(lock);
    const StreamingDesktopEventV1 &e = event.base;
    if (e.kind == STREAMING_FOCUSED_POLL) {
      absolute = e.flags & STREAMING_ABSOLUTE_POINTER;
      askedAt = ms;
      uint32_t n = 0;
      for (int id = 1; id <= STREAMING_LOCAL_KEYBOARD_GRAB && n < capacity; ++id) {
        if (!(actions & (1u << id))) continue;
        out[n] = StreamingInputReportV1{}; out[n].base.kind = STREAMING_LOCAL_ACTION; out[n].base.x = id; ++n;
      }
      actions = 0;
      return int32_t(n + mouse.take(out + n, capacity - n));
    }
    if (!(e.flags & STREAMING_INPUT_LAYER)) return STREAMING_DESKTOP_DEFAULT;
    if (!open) return 0; // the end of a press that closed it
    if (e.kind == STREAMING_KEY_DOWN) {
      if (opener) { opener = 0; changed(); } // the hints follow what is used
      key(e.code, false);
    } else if (e.kind == STREAMING_MOUSE_WHEEL && e.dy) move(e.dy > 0 ? -1 : 1);
    else if (e.kind == STREAMING_MOUSE_DOWN && e.code == 3) back();
    else if (e.kind == STREAMING_MOUSE_MOVE || e.kind == STREAMING_MOUSE_DOWN || e.kind == STREAMING_TOUCH_DOWN) {
      const bool placed = e.kind == STREAMING_TOUCH_DOWN || e.flags & STREAMING_ABSOLUTE_POINTER, press = e.kind == STREAMING_TOUCH_DOWN || (e.kind == STREAMING_MOUSE_DOWN && e.code == 1);
      int at = level().index;
      if (placed) at = rowAt(e);
      else { // no pointer to see, so pushing the mouse moves the selection
        pushed += e.dy;
        if (std::abs(pushed) >= 40) { move(pushed < 0 ? -1 : 1); pushed = 0; }
        at = level().index;
      }
      if (at < -1 && press) { level().index = at == -2 ? level().first - 1 : level().first + MOST; rebuild(); }
      else if (at >= 0) { if (at != level().index) { level().index = at; changed(); } if (press) pick(ms); }
    }
    return 0;
  }
  // Every key press in Tsuki's window, before Tsuki sees it. It keeps
  // Ctrl+Alt+Shift combinations from plugins and leaves out repeats.
  void watch(uint32_t code, bool shortcutKeys, bool repeat) {
    enum { KEY_O = 18 };
    hold h(lock);
    if (!canDraw || !canAct) return;
    if (code == KEY_O && shortcutKeys && !repeat) open ? shut() : show(nullptr);
    else if (repeat && open && !opener) key(code, true);
  }

  static std::string savedOrder() {
#ifdef _WIN32
    return readFile(sharedFolder(programFolder()) + L"controllers.json");
#else
    return readFile(sharedFolder() + "controllers.json");
#endif
  }
  static void *graphs(const char *name) { // our Performance Graphs plugin, if it is in this stream
    return pluginExport(PLUGIN_FILE("core.video-draw.xanderfrangos.graphs"), name);
  }

  // For the drawing half.
  struct Shown {
    enum Kind { Nothing, Card, Notice } kind = Nothing;
    bool left = false; // beside the picture instead of in front of it
    uint32_t opening = 0;
    MenuView view;
    std::wstring title, text;
  };
  uint32_t version() { hold h(lock); return changes; }
  uint32_t opening() { // asked at every refresh, which Tsuki's questions don't stop
    hold h(lock);
    if (open && !saidSo && waits()) { saidSo = true; changed(); }
    return open ? openings : 0;
  }
  bool pointing() { hold h(lock); return std::any_of(hands.begin(), hands.end(), [](const auto &one) { return one.second.mouse; }); }
  Shown look() {
    hold h(lock);
    Shown s;
    if (open) {
      rebuild(false);
      s.kind = Shown::Card; s.opening = openings;
      const Page page = level().page;
      s.left = page == Page::Settings || page == Page::Vsync || page == Page::Choices;
      s.view = view;
    } else if (std::any_of(hands.begin(), hands.end(), [](const auto &one) { return one.second.mouse; })) {
      s.kind = Shown::Notice;
      s.title = L"Gamepad mouse mode is on";
      s.text = shortcut == Shortcut::HoldStart || rows.stream.unknown ? L"Turn it off from the Tsuki menu" : L"Hold Start to turn it off";
    }
    return s;
  }
  // Where the card is in the window, in parts of it, so a pointer can find the rows
  void placed(const MenuPlace &p, float x, float y, float width, float height) { hold h(lock); place = p; cardX = x; cardY = y; windowW = width; windowH = height; }

private:
  using hold = std::unique_lock<std::mutex>;
  enum class Page { Main, Advanced, Settings, Vsync, Choices };
  struct Level { Page page; Item setting = Item::None; int index = 0, first = 0; };
  struct Row { Item item; std::string value; };
  static constexpr int MOST = 8;
  static constexpr uint32_t NAVIGATOR = ~0u; // stands for the controller that Tsuki passes on
  static constexpr const char *PICTURE_PAGE = "core.video-draw.xanderfrangos.picture";
  enum class Asked { Setting, Again, End }; // what Tsuki was asked for last
  std::mutex lock;
  std::function<void()> onChange;
  LiveRows rows;
  Viewer tsuki;
  std::wstring game;
  Background background;
  Shortcut shortcut = Shortcut::FourButtons;
  bool canDraw = false, canAct = false, hasPads = false, open = false, absolute = false, leaving = false,
       closed = false, // since the controllers were last read
       quitting = false;
  int count = 0; // controllers
  uint32_t opener = 0, family = UnknownPad; // the controller in use, or 0 for the keyboard
  std::vector<Level> levels;
  std::vector<Row> items;
  MenuView view;
  std::wstring note; // how the last change went, until something else happens
  Asked asked = Asked::Setting;
  uint64_t askedTsukiAt = 0; // 0 if it isn't waiting
  bool saidSo = false;       // that it waits
  int pushed = 0;
  uint32_t actions = 0, changes = 0, openings = 0, guideFor = 0;
  uint64_t guideUntil = 0, askedAt = 0;
  std::map<uint32_t, Hand> hands;
  PadMouse mouse;
  MenuPlace place;
  float cardX = 0, cardY = 0, windowW = 0, windowH = 0;

  Level &level() { return levels.back(); }
  void changed() { ++changes; if (onChange) onChange(); }
  static uint32_t swapped(uint32_t b) { return (b & ~uint32_t(A | B | X | Y)) | (b & A ? uint32_t(B) : 0) | (b & B ? uint32_t(A) : 0) | (b & X ? uint32_t(Y) : 0) | (b & Y ? uint32_t(X) : 0); }

  void show(const Pad *pad) {
    opener = pad ? pad->device : 0; family = pad ? pad->family : uint32_t(UnknownPad);
    open = true; pushed = 0; ++openings; place = {};
    levels.assign(1, {Page::Main});
    rebuild();
  }
  void shut() { if (!open) return; open = false; closed = true; note.clear(); changed(); }
  void back() { if (levels.size() <= 1) return shut(); levels.pop_back(); note.clear(); rebuild(); }
  // If the menu is closed, bad news about a setting waits until it is opened again
  void say(const wchar_t *what, bool bad) { if (open || bad) note = what; if (open) rebuild(); }
  // While Tsuki asks the user something, it passes on no controller and takes nothing else
  bool waits() const { return askedTsukiAt && tsuki.busy() && SDL_GetTicks64() >= askedTsukiAt + patience; }
  bool request(Asked what, const std::string &how) {
    if (!tsuki.ask(how)) { if (askedTsukiAt) askedTsukiAt = 1; return false; } // says at once what it waits for
    asked = what; askedTsukiAt = std::max<uint64_t>(SDL_GetTicks64(), 1); saidSo = false;
    note.clear();
    return true;
  }
  void heard() {
    using Went = Viewer::Went;
    const Went how = tsuki.finished();
    if (how == Went::Nowhere) return;
    askedTsukiAt = 0;
    const bool end = asked == Asked::End;
    switch (how) {
      case Went::Applied: return say(L"Applied and saved.", false);
      case Went::Saved: return say(L"Saved. May take effect next stream.", false);
      case Went::Accepted: return say(end ? L"Ending the session..." : L"Reconnecting to this game...", false);
      case Went::Refused: return say(end ? L"The session was not ended." : open ? L"Not changed." : L"The last change was not made.", !end);
      default: return say(end ? L"The session may not have ended." : L"Couldn't confirm the change. Look at its value before you try again.", !end);
    }
  }
  void push(Page page, Item setting = Item::None) {
    Level next{page, setting};
    note.clear();
    if (page == Page::Choices) { // opens on the one in use
      const std::string now = rows.value(setting);
      const auto all = rows.choices(setting);
      for (size_t i = 0; i < all.size(); ++i) if (all[i].value == now) next.index = int(i);
    }
    levels.push_back(next);
    rebuild();
  }
  void move(int by) { const int n = int(items.size()); if (n) { level().index = (level().index + by + n) % n; rebuild(); } }
  void key(uint32_t code, bool repeat) {
    enum { KEY_A = 4, KEY_D = 7, KEY_E = 8, KEY_Q = 20, KEY_S = 22, KEY_W = 26, ENTER = 40, ESCAPE = 41, BACKSPACE = 42, DOWN_ARROW = 81, UP_ARROW = 82, PAD_ENTER = 88 };
    if (code == UP_ARROW || code == KEY_W) move(-1);
    else if (code == DOWN_ARROW || code == KEY_S) move(1);
    else if (repeat) return;
    else if (code == ENTER || code == PAD_ENTER || code == KEY_E) pick(SDL_GetTicks64());
    else if (code == BACKSPACE || code == ESCAPE || code == KEY_Q) back();
  }
  void steer(Hand &hand, const Pad &pad, uint32_t pressed, uint64_t ms) {
    if (rows.stream.swapFaces) pressed = swapped(pressed);
    const int to = pad.state.buttons & UP || pad.state.ly > 16384 ? -1 : pad.state.buttons & DOWN || pad.state.ly < -16384 ? 1 : 0;
    if ((pressed || to) && opener != pad.device) { opener = pad.device; family = pad.family; changed(); }
    if (to && (to != hand.way || ms >= hand.again)) { move(to); hand.again = ms + (to != hand.way ? 400 : 120); }
    hand.way = to;
    if ((pad.state.buttons & CHORD) == CHORD && (hand.before & CHORD) != CHORD) shut();
    else if (pressed & A) pick(ms);
    else if (pressed & B) back();
  }
  // Holding Start turns gamepad mouse mode on and off, if Tsuki's setting allows
  // it. The game has seen Start by then, so it is let go a moment before Tsuki
  // would switch to a mouse mode of its own. In the sandbox that setting isn't known,
  // so there Start is left to Tsuki, and only the menu turns ours on.
  bool canPoint() const { return canAct && hasPads && (rows.stream.padMouse || rows.stream.address.empty()); }
  void holdStart(Hand &hand, uint32_t now, uint32_t pressed, uint64_t ms) {
    if (!canPoint() || rows.stream.unknown || shortcut == Shortcut::HoldStart) return;
    if (pressed & START) hand.startAt = ms;
    if (!hand.startAt) return;
    if (now & START) { if (ms - hand.startAt >= 700) hand.hidden |= START; return; }
    if (ms - hand.startAt > Hand::LONG) point(hand, ms);
    hand.startAt = 0;
  }
  void point(Hand &hand, uint64_t ms) {
    hand.mouse = !hand.mouse;
    mouse.letGo(hand);
    hand.movedAt = ms;
    changed();
  }

  // The rows of the page on screen. Other plugins' settings decide some of them.
  void rebuild(bool tell = true) {
    if (levels.empty()) return;
    while (levels.size() > 1 && level().page == Page::Choices && !rows.offers(level().setting)) levels.pop_back(); // it is gone, or can't be changed any more
    Level &l = level();
    items.clear();
    view = MenuView();
    const auto add = [&](Item item, const wchar_t *label, bool submenu = false) { items.push_back({item, ""}); view.rows.push_back({label, L"", submenu, false}); };
    const auto setting = [&](Item item) { items.push_back({item, ""}); view.rows.push_back({LiveRows::label(item), rows.shown(item), !rows.toggles(item), false}); };
    const auto pointing = [&] { const auto at = hands.find(opener); return at != hands.end() && at->second.mouse; };
    switch (l.page) {
      case Page::Main:
        view.title = L"Tsuki"; view.subtitle = game;
        add(Item::Disconnect, L"Disconnect");
        if (!rows.stream.address.empty() || rows.remote) add(Item::EndSession, L"End Session");
        if (canPoint() && opener) add(Item::PadMouse, pointing() ? L"Turn Off Gamepad Mouse Mode" : L"Turn On Gamepad Mouse Mode");
        if (hasPads && count) add(Item::Guide, L"Press Guide Button");
        if (canAct || !rows.settings().empty()) add(Item::Advanced, L"Advanced", true);
        break;
      case Page::Advanced:
        view.title = L"Tsuki"; view.subtitle = L"Advanced";
        if (canAct) add(Item::Stats, L"Toggle Stream Statistics");
        if (!rows.settings().empty()) add(Item::Settings, L"Change Settings", true);
        if (canAct) {
          add(Item::FullScreen, L"Toggle Full Screen");
          add(Item::Minimize, L"Minimize");
          add(Item::MouseMode, absolute ? L"Use Mouse Mode for Games" : L"Use Mouse Mode for the Desktop");
        }
        break;
      case Page::Settings:
        view.title = L"Advanced"; view.subtitle = L"Change Settings";
        view.footnote = rows.remote ? std::wstring(L"V-Sync and bitrate reconnect the stream. Tsuki asks you before it does that. For VRR, close this menu and press ") + (opener ? L"Start+Select+X." : L"Ctrl+Alt+Shift+I.") :
                        rows.later() ? L"Picture effects change with the next stream. Anything else applies now and is saved." : L"Changes apply now and are saved for later streams.";
        for (const Item i : rows.settings()) setting(i);
        break;
      case Page::Vsync:
        view.title = L"Change Settings"; view.subtitle = L"V-Sync";
        view.footnote = L"Changing V-Sync or VRR reconnects the stream, and is saved for this game.";
        for (const Item i : rows.vsyncPage()) setting(i);
        break;
      case Page::Choices: {
        view.title = L"Change Settings"; view.subtitle = LiveRows::label(l.setting);
        if (l.setting == Item::Bitrate) view.footnote = L"Changing the bitrate reconnects the stream, and is saved for this game.";
        const std::string now = rows.value(l.setting);
        for (const Choice &c : rows.choices(l.setting)) { items.push_back({Item::Choice, c.value}); view.rows.push_back({c.label, c.note, false, c.value == now}); }
      }
    }
    const int n = int(items.size());
    if (!n) return back();
    // Rows come and go, so keep the selection on one, and in view
    l.index = std::clamp(l.index, 0, n - 1);
    l.first = std::clamp(std::clamp(l.first, l.index - MOST + 1, l.index), 0, std::max(0, n - MOST));
    view.selected = l.index; view.first = l.first; view.most = MOST;
    view.align = l.page != Page::Main && l.page != Page::Advanced;
    view.note = waits() ? L"Waiting for Tsuki..." : note;
    view.away = waits() && opener == NAVIGATOR;
    if (!opener) view.hints = {{L"Enter", KEYS, L"Select"}, {L"Backspace", KEYS, L"Back"}};
    else for (const bool yes : {true, false}) view.hints.push_back(glyph(yes != rows.stream.swapFaces, yes ? L"Select" : L"Back"));
    if (tell) changed();
  }
  static constexpr Colour KEYS = 0xffe6e8ee;
  // SDL names Nintendo's buttons by their labels, so A and B are right there too.
  MenuHint glyph(bool a, const wchar_t *text) const {
    if (family == PlayStationPad) return {a ? L"\u2715" : L"\u25cb", a ? 0xff7cb2e8 : 0xfff06a6a, text};
    if (family == NintendoPad) return {a ? L"A" : L"B", 0xffe6e8ee, text};
    return {a ? L"A" : L"B", a ? 0xff6cc24a : 0xffe5534b, text};
  }

  void pick(uint64_t ms) {
    if (level().index >= int(items.size())) return;
    const Row row = items[size_t(level().index)];
    switch (row.item) {
      case Item::Advanced: return push(Page::Advanced);
      case Item::Settings: return push(Page::Settings);
      case Item::VsyncPage: return push(Page::Vsync);
      case Item::Choice: { // back to the setting, which shows the new value
        const Item setting = level().setting;
        levels.pop_back();
        return change(setting, row.value);
      }
      default: break;
    }
    if (level().page == Page::Settings || level().page == Page::Vsync) {
      if (rows.toggles(row.item)) return change(row.item, rows.other(row.item));
      return push(Page::Choices, row.item);
    }
    if (row.item == Item::EndSession && rows.remote && !request(Asked::End, "{\"op\":\"end\"}")) return rebuild();
    shut();
    const auto local = [&](int id) { actions |= 1u << id; };
    switch (row.item) {
      case Item::EndSession: if (!rows.remote) { quitting = true; leave(); } break;
      case Item::Disconnect: leave(); break;
      case Item::PadMouse: { const auto at = hands.find(opener); if (at != hands.end()) point(at->second, ms); break; }
      case Item::Guide: guideFor = opener; guideUntil = ms + 300; break;
      case Item::Stats: {
        if (rows.remote) { tsuki.toggleStats(); break; }
        const auto also = reinterpret_cast<int (*)()>(graphs("tsuki_graphs_toggle_v1"));
        if (!also || also()) local(STREAMING_LOCAL_STATS);
        break;
      }
      case Item::FullScreen: local(STREAMING_LOCAL_FULLSCREEN); break;
      case Item::Minimize: local(STREAMING_LOCAL_MINIMIZE); break;
      case Item::MouseMode: local(STREAMING_LOCAL_MOUSE_MODE); break;
      default: break;
    }
  }
  // Tsuki only takes actions while its window is focused. The buttons that mean
  // disconnect work from the couch either way.
  void leave() { leaving = hasPads; if (canAct) actions |= 1u << STREAMING_LOCAL_DISCONNECT; }
  void change(Item item, const std::string &to) {
    if (rows.remote) { // the row changes once Tsuki has
      const std::string how = rows.change(item, to).ask;
      if (!how.empty()) request(item == Item::Vsync || item == Item::Bitrate ? Asked::Again : Asked::Setting, how);
      return rebuild();
    }
    const LiveRows::Change c = rows.change(item, to);
    note.clear();
    if (!c.page.empty()) background.save(c.page, c.key, c.value);
    if (c.failed) note = L"Not changed.";
    if (c.later) note = L"Takes effect with the next stream.";
    if (!c.again.empty()) { // the Gamepad UI saves it and starts the stream again
      if (writeFile(rows.stream.answer, c.again)) { shut(); return leave(); }
      note = L"Not changed. This could not be saved.";
    }
    rebuild();
  }
  // Without our Gamepad UI only the host knows the name. That can take a moment.
  void findName() {
    if (!game.empty() || rows.stream.address.empty()) return;
    const std::string address = rows.stream.address, id = rows.stream.app;
    background.run([this, address, id](const FilePath &program) {
      const std::string all = "\n" + runProgram(program, {"list-apps", address}, 10000, nullptr, &background.stopping);
      const size_t at = all.find("\n" + id + "\t");
      if (at == std::string::npos) return;
      const size_t from = at + id.size() + 2;
      const Json name = Json::parse(all.substr(from, all.find_first_of("\r\n", from) - from));
      hold h(lock);
      game = wide(name.text);
      if (open) rebuild();
    });
  }
  // The stream is over once every half has closed. Saves what is left, and then
  // ends the game on the PC if that was picked.
  void ended(hold &h, bool on) {
    if (on || canDraw || canAct || hasPads) return;
    const bool quit = quitting && !rows.stream.address.empty();
    const std::string address = rows.stream.address;
    quitting = false;
    h.unlock();
    if (quit) background.run([address](const FilePath &program) { runProgram(program, {"quit", address}, 6000); });
    background.finish();
    h.lock();
  }
  int rowAt(const StreamingDesktopEventV1 &e) const {
    if (!e.width || !e.height) return -1;
    return place.at(float(e.x) / e.width * windowW - cardX, float(e.y) / e.height * windowH - cardY);
  }
};
