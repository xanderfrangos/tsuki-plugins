#pragma once
// In Tsuki's sandbox, only Tsuki can open the menu, for Start+Y. So here player one's
// shortcut becomes a short press of those two, which Tsuki keeps from the game. It looks
// for the shortcut on the other controllers itself. The controller half can't tell whether
// the menu opened. For streams without it, holding Start+Select+L1+R1 a little longer
// still disconnects.
#include "hands.h"

class Knock {
public:
  static constexpr uint32_t OPENER = START | Y;
  static constexpr uint64_t PRESS = 80, LEAVE = 1500; // ms
  bool on = false;
  Shortcut how = Shortcut::FourButtons;

  // What Tsuki gets from player one, who has this controller
  void look(StreamingPadV1 &pad, uint32_t device, uint64_t ms) {
    if (!on) return;
    const uint32_t now = pad.buttons;
    ++ms; // 0 means that nothing was pressed
    if (device != who) { who = device; hand = {}; hand.before = now; since = 0; return; } // nothing held at the start counts
    hand.hidden &= now;
    if (!since && hand.opens(now, how, ms)) { since = ms; hand.hidden |= now; hand.held = hand.tap = 0; }
    hand.before = now;
    pad.buttons = hand.visible(now);
    if (!since) return;
    const uint64_t passed = ms - since;
    if (passed < PRESS) { pad = {}; pad.buttons = OPENER; } // Tsuki wants exactly these
    else if (passed >= LEAVE && (now & CHORD) == CHORD) { pad = {}; pad.buttons = CHORD; }
    else if (!hand.hidden) since = 0;
  }

private:
  Hand hand;
  uint32_t who = 0;
  uint64_t since = 0;
};
