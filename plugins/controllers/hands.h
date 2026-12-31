#pragma once
// What each controller does outside the menu: the buttons that open it, held
// back from the game as in the fork (handleGamepadMenuTriggerButton in its
// gamepad.cpp), and using a controller as a mouse. The menu calls this with its
// lock held.
#include <cmath>
#include <cstring>
#include <map>
#include <vector>
#include "players.h"
#include "provider_extensions.h"

enum class Shortcut { FourButtons, StartSelect, HoldSelect, HoldStart };
inline Shortcut shortcutNamed(const char *setting) {
  const auto is = [&](const char *v) { return setting && !std::strcmp(setting, v); };
  return is("Start+Select") ? Shortcut::StartSelect : is("Hold Select") ? Shortcut::HoldSelect : is("Hold Start") ? Shortcut::HoldStart : Shortcut::FourButtons;
}
enum : uint32_t { STATS = BACK | L1 | R1 | 0x4000, UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000 };

struct Hand { // one controller
  static constexpr uint64_t LONG = 750, TOGETHER = 120, TAP = 60;
  uint32_t before = 0; // buttons at the last look
  uint32_t hidden = 0; // from the game, until they are let go
  uint32_t held = 0;   // maybe opening the menu, so the game doesn't know yet
  uint32_t tap = 0;    // was held back, but only tapped, so the game gets it now
  uint64_t deadline = 0, tapEnd = 0, startAt = 0, again = 0;
  int way = 0; // in the menu
  bool mouse = false, stats = false;
  uint32_t clicks = 0, arrows = 0;
  uint64_t movedAt = 0;

  // Whether this opens the menu. The four buttons always do, since Tsuki
  // disconnects on them.
  bool opens(uint32_t now, Shortcut how, uint64_t ms) {
    const uint32_t pressed = now & ~before, released = before & ~now;
    const uint32_t keys = how == Shortcut::StartSelect ? START | BACK : how == Shortcut::HoldSelect ? uint32_t(BACK) : how == Shortcut::HoldStart ? uint32_t(START) : 0;
    if (tap && ms >= tapEnd) tap = 0;
    if ((now & CHORD) == CHORD && (before & CHORD) != CHORD) return true;
    if (!keys) return false;
    if (const uint32_t up = released & held) { // a quick tap was meant for the game
      held &= ~up; tap |= up; tapEnd = ms + TAP;
    }
    if (const uint32_t key = pressed & keys) {
      if (how == Shortcut::StartSelect && ((held | key) & keys) == keys && !(now & ~hidden & ~keys)) return true;
      if (!held && !(now & ~hidden & ~key)) { held = key; deadline = ms + (how == Shortcut::StartSelect ? TOGETHER : LONG); }
      else held = 0;
    } else if (pressed) held = 0; // together with another button it is the game's
    if (!held || ms < deadline) return false;
    if (how != Shortcut::StartSelect) return true;
    held = 0; // the other button didn't follow
    return false;
  }
  uint32_t visible(uint32_t now) const { return (now | tap) & ~hidden & ~held; }
};

// Mouse input made from controllers, until Tsuki asks for it
class PadMouse {
public:
  void drive(Hand &h, const StreamingPadV1 &s, uint32_t buttons, uint64_t ms) {
    const float passed = float(std::min<uint64_t>(ms - h.movedAt, 50)) / 50;
    h.movedAt = ms;
    // The fork's speed: the stick pushed further counts, and faster towards the edge
    const bool left = std::abs(int(s.lx)) + std::abs(int(s.ly)) > std::abs(int(s.rx)) + std::abs(int(s.ry));
    x += speed(left ? s.lx : s.rx) * passed;
    y -= speed(left ? s.ly : s.ry) * passed;
    static const struct { uint32_t button; int mouse; } map[] = {{A, 1}, {X, 2}, {B, 3}, {L1, 4}, {R1, 5}};
    for (auto &m : map) if ((buttons ^ h.clicks) & m.button) click(m.mouse, (buttons & m.button) != 0);
    h.clicks = buttons & (A | B | X | L1 | R1);
    const uint32_t pressed = buttons & ~h.arrows;
    if (pressed & (UP | DOWN)) add(STREAMING_SEND_SCROLL, 0, pressed & UP ? 1 : -1);
    if (pressed & (LEFT | RIGHT)) add(STREAMING_SEND_SCROLL, pressed & RIGHT ? 1 : -1, 0);
    h.arrows = buttons & 15;
  }
  void letGo(Hand &h) {
    static const struct { uint32_t button; int mouse; } map[] = {{A, 1}, {X, 2}, {B, 3}, {L1, 4}, {R1, 5}};
    for (auto &m : map) if (h.clicks & m.button) click(m.mouse, false);
    h.clicks = h.arrows = 0;
  }
  uint32_t take(StreamingInputReportV1 *out, uint32_t capacity) {
    uint32_t n = 0;
    const int dx = int(x), dy = int(y);
    if ((dx || dy) && n < capacity) { out[n] = report(STREAMING_SEND_RELATIVE, dx, dy); ++n; x -= float(dx); y -= float(dy); }
    size_t used = 0;
    while (used < waiting.size() && n < capacity) out[n++] = waiting[used++];
    waiting.erase(waiting.begin(), waiting.begin() + long(used));
    return n;
  }
  void drop() { waiting.clear(); x = y = 0; } // nobody asks: the window isn't in use

private:
  float x = 0, y = 0;
  std::vector<StreamingInputReportV1> waiting;
  static float speed(int axis) {
    const float v = std::pow(axis / 32766.0f * 4, 3.0f);
    return std::fabs(v) > 2 ? v - 2 * (v > 0 ? 1.0f : -1.0f) : 0;
  }
  static StreamingInputReportV1 report(uint32_t kind, int x, int y) { StreamingInputReportV1 r{}; r.base.kind = kind; r.base.x = x; r.base.y = y; return r; }
  void add(uint32_t kind, int x, int y) { if (waiting.size() < 64) waiting.push_back(report(kind, x, y)); }
  void click(int button, bool down) { waiting.push_back(report(STREAMING_SEND_BUTTON, button, down)); }
};
