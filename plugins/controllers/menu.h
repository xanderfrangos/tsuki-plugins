// The in-stream menu: opened by a controller or the keyboard, drawn over the
// stream, and in between the controllers and the game while it is open.
#pragma once
#include <functional>
#include <map>
#include <mutex>
#include "canvas.h"
#include "players.h"
#include "provider_extensions.h"

class Menu {
public:
  enum Action { Resume, Stats, Graphs, FullScreen, Minimize, MouseMode, PressGuide, Disconnect };
  struct Item { Action action; std::wstring label; };
  struct Glyphs { const wchar_t *yes, *no; };

  // The halves say when they run. Without the picture there is no menu, and the
  // buttons that open it disconnect, as they do in Tsuki.
  void drawing(bool on) { hold h(lock); canDraw = on; if (!on) shut(); }
  void listening(bool on) { hold h(lock); canAct = on; actions = 0; }
  void playing(bool on) { hold h(lock); hasPads = on; hands.clear(); leaving = false; guideUntil = 0; }
  bool isOpen() { hold h(lock); return open; }

  // Takes the menu's input out of what the controllers sent.
  void filter(std::vector<Pad> &pads, uint64_t ms) {
    hold h(lock);
    for (auto it = hands.begin(); it != hands.end();) // gone controllers
      it = std::any_of(pads.begin(), pads.end(), [&](const Pad &p) { return p.device == it->first; }) ? std::next(it) : hands.erase(it);
    for (Pad &pad : pads) {
      Hand &hand = hands[pad.device];
      const uint32_t down = pad.state.buttons, pressed = down & ~hand.before;
      if (canDraw && (down & CHORD) == CHORD && (hand.before & CHORD) != CHORD) {
        family = pad.family; keyboard = false;
        open ? shut() : show();
      } else if (open) {
        const int to = way(pad.state);
        if (to && (to != hand.way || ms >= hand.again)) { move(to); hand.again = ms + (to != hand.way ? 400 : 120); }
        hand.way = to;
        if (pressed || to) { if (keyboard || family != pad.family) changed = true; family = pad.family; keyboard = false; }
        if (pressed & 0x1000) pick(ms);
        else if (pressed & (0x2000 | START)) shut();
      }
      hand.before = down;
    }
    for (Pad &pad : pads) {
      Hand &hand = hands[pad.device];
      if (open) { pad.state = M7PadV1{}; continue; }
      // What was pressed for the menu stays hidden until it is let go.
      hand.hidden = pad.state.buttons & (closed ? ~0u : hand.hidden);
      pad.state.buttons &= ~hand.hidden;
    }
    if (!open) closed = false;
  }
  // The buttons the menu presses for player one.
  uint32_t presses(uint64_t ms) {
    hold h(lock);
    const uint32_t extra = (ms < guideUntil ? uint32_t(GUIDE) : 0) | (leaving ? uint32_t(CHORD) : 0);
    leaving = false; // Tsuki remembers it from a single read
    return extra;
  }

  // Tsuki's window input. Returns the number of reports, or M7_DESKTOP_DEFAULT
  // for whatever isn't meant for the menu.
  int32_t input(const M7FocusedEventV1 &event, M7InputReportV1 *out, uint32_t capacity, uint64_t ms) {
    hold h(lock);
    const M7DesktopEventV1 &e = event.base;
    if (e.kind == M7_FOCUSED_POLL) {
      absolute = e.flags & M7_ABSOLUTE_POINTER;
      uint32_t n = 0;
      for (int id = 1; id <= M7_LOCAL_KEYBOARD_GRAB && n < capacity; ++id) {
        if (!(actions & (1u << id))) continue;
        out[n] = M7InputReportV1{}; out[n].base.kind = M7_LOCAL_ACTION; out[n].base.x = id; ++n;
      }
      actions = 0;
      return int32_t(n);
    }
    enum { KEY_O = 18, ENTER = 40, ESCAPE = 41, SPACE = 44, DOWN = 81, UP = 82, PAD_ENTER = 88 };
    const bool down = e.kind == M7_KEY_DOWN;
    if ((down || e.kind == M7_KEY_UP) && e.code == KEY_O) {
      if (down && canDraw && (e.modifiers & 7) == 6) { // Ctrl and Alt. Tsuki keeps Ctrl+Alt+Shift for itself
        if (!ours) { keyboard = true; open ? shut() : show(); }
        ours = true;
        return 0;
      }
      if (ours) { ours = down; return 0; }
    }
    if (!(e.flags & M7_INPUT_LAYER)) return M7_DESKTOP_DEFAULT;
    if (!open) return 0; // the end of a press that closed it
    if (down) {
      if (!keyboard) { keyboard = true; changed = true; }
      if (e.code == UP) move(-1);
      else if (e.code == DOWN) move(1);
      else if (e.code == ENTER || e.code == PAD_ENTER || e.code == SPACE) pick(ms);
      else if (e.code == ESCAPE) shut();
    } else if (e.kind == M7_MOUSE_WHEEL && e.dy) move(e.dy > 0 ? -1 : 1);
    else if (e.kind == M7_MOUSE_MOVE || e.kind == M7_MOUSE_DOWN || e.kind == M7_TOUCH_DOWN) {
      const bool placed = e.kind == M7_TOUCH_DOWN || e.flags & M7_ABSOLUTE_POINTER;
      int at = placed ? rowAt(e) : row;
      if (!placed) { // no pointer to see, so pushing the mouse moves the selection
        pushed += e.dy;
        if (std::abs(pushed) >= 40) { move(pushed < 0 ? -1 : 1); pushed = 0; }
      } else if (at >= 0 && at != row) { row = at; changed = true; }
      if (at >= 0 && e.kind != M7_MOUSE_MOVE && (e.kind == M7_TOUCH_DOWN || e.code == 1)) pick(ms);
    }
    return 0;
  }

  // For the drawing half.
  bool take(bool fresh) { hold h(lock); const bool now = open && (changed || fresh); if (now) changed = false; return now; }
  bool stale() { hold h(lock); return changed; }
  std::unique_ptr<Canvas> paint(float scale, int maxHeight) {
    hold h(lock);
    constexpr float WIDTH = 420, PAD = 28, ROW = 52, HEAD = 42, FOOT = 46;
    constexpr Colour SURFACE = 0xf0181a1f, EDGE = 0x24ffffff, INK = 0xfff2f2f2, QUIET = 0xffa0a3a8, PICK = 0xff338ced;
    const float height = PAD * 2 + HEAD + ROW * items.size() + FOOT;
    scale = std::min(scale, maxHeight / height);
    std::unique_ptr<Canvas> c(new Canvas(int(WIDTH * scale), int(height * scale), scale));
    c->box(0, 0, WIDTH, height, 18, SURFACE);
    c->outline(0.75f, 0.75f, WIDTH - 1.5f, height - 1.5f, 17, 1.5f, EDGE);
    c->text(WIDTH / 2, PAD - 2, L"STREAM MENU", 15, true, QUIET, Canvas::Centre);
    first = (PAD + HEAD) / height; each = ROW / height;
    for (size_t i = 0; i < items.size(); ++i) {
      const float y = PAD + HEAD + ROW * float(i);
      if (int(i) == row) c->box(PAD, y + 3, WIDTH - PAD * 2, ROW - 6, 10, PICK);
      c->text(PAD + 20, y + 11, items[i].label, 20, int(i) == row, int(i) == row ? 0xffffffff : INK);
    }
    const Glyphs g = keyboard ? Glyphs{L"Enter", L"Esc"} : family == PlayStationPad ? Glyphs{L"\u2715", L"\u25cb"} : Glyphs{L"A", L"B"};
    float x = PAD + 20;
    const float y = height - PAD - 24;
    for (auto &hint : {std::make_pair(g.yes, L"Select"), std::make_pair(g.no, L"Back to the game")}) {
      const float w = std::max(24.0f, c->textWidth(hint.first, 13, true) + 14);
      c->outline(x, y, w, 24, 12, 1.5f, QUIET);
      c->text(x + w / 2, y + 3, hint.first, 13, true, INK, Canvas::Centre);
      x += w + 8;
      x += c->text(x, y + 2, hint.second, 14, false, QUIET) + 24;
    }
    return c;
  }
  void placed(const float at[4]) { hold h(lock); std::copy(at, at + 4, area); }

private:
  using hold = std::lock_guard<std::mutex>;
  struct Hand { uint32_t before = 0, hidden = 0; int way = 0; uint64_t again = 0; };
  std::mutex lock;
  bool canDraw = false, canAct = false, hasPads = false, open = false, changed = false, keyboard = false, absolute = false, ours = false, leaving = false,
       closed = false; // since the controllers were last read
  std::vector<Item> items;
  int row = 0, pushed = 0;
  uint32_t family = UnknownPad, actions = 0;
  uint64_t guideUntil = 0;
  std::map<uint32_t, Hand> hands;
  float area[4] = {}, first = 0, each = 1; // where it was drawn, for the pointer

  static int (*graphs())(int) {
    const HMODULE dll = GetModuleHandleW(L"core.video-draw.xanderfrangos.graphs.dll");
    return dll ? reinterpret_cast<int (*)(int)>(reinterpret_cast<void *>(GetProcAddress(dll, "tsuki_graphs_show_v1"))) : nullptr;
  }
  void show() {
    items.clear();
    items.push_back({Resume, L"Back to the game"});
    if (canAct) items.push_back({Stats, L"Show or hide stats"});
    if (auto g = graphs()) items.push_back({Graphs, g(-1) ? L"Hide performance graphs" : L"Show performance graphs"});
    if (canAct) {
      items.push_back({FullScreen, L"Full screen on or off"});
      items.push_back({Minimize, L"Minimize"});
      items.push_back({MouseMode, absolute ? L"Mouse mode for games" : L"Mouse mode for the desktop"});
    }
    if (hasPads) items.push_back({PressGuide, L"Press the Guide button"});
    items.push_back({Disconnect, L"Disconnect"});
    row = 0; pushed = 0; open = changed = true;
  }
  void shut() { if (open) changed = closed = true; open = false; }
  void move(int by) { row = (row + by + int(items.size())) % int(items.size()); changed = true; }
  void pick(uint64_t ms) {
    const Action what = items[size_t(row)].action;
    shut();
    switch (what) {
      case Stats: actions |= 1u << M7_LOCAL_STATS; break;
      case FullScreen: actions |= 1u << M7_LOCAL_FULLSCREEN; break;
      case Minimize: actions |= 1u << M7_LOCAL_MINIMIZE; break;
      case MouseMode: actions |= 1u << M7_LOCAL_MOUSE_MODE; break;
      case Graphs: if (auto g = graphs()) g(!g(-1)); break;
      case PressGuide: guideUntil = ms + 100; break;
      // Tsuki only takes actions while its window is focused. The buttons that
      // mean disconnect work from the couch either way.
      case Disconnect: leaving = hasPads; if (canAct) actions |= 1u << M7_LOCAL_DISCONNECT; break;
      case Resume: break;
    }
  }
  static int way(const M7PadV1 &s) {
    if (s.buttons & 1 || s.ly > 18000) return -1;
    return s.buttons & 2 || s.ly < -18000 ? 1 : 0;
  }
  int rowAt(const M7DesktopEventV1 &e) const {
    if (!e.width || !e.height || area[2] <= 0) return -1;
    const float x = (float(e.x) / e.width - area[0]) / area[2], y = (float(e.y) / e.height - area[1]) / area[3];
    const int at = int(std::floor((y - first) / each));
    return x >= 0 && x <= 1 && at >= 0 && at < int(items.size()) ? at : -1;
  }
};
