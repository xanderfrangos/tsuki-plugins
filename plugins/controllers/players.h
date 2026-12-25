// Decides which physical controller is which player. No SDL or Tsuki calls in
// here, so test_players.cpp can check it on its own.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>
#include "media_provider.h"
#include "fork/app/streaming/input/gamepadstickmerge.h"

enum Family : uint32_t { UnknownPad, XboxPad, PlayStationPad, NintendoPad, SteamPad };
enum : uint32_t { START = 0x0010, BACK = 0x0020, L1 = 0x0100, R1 = 0x0200, GUIDE = 0x0400,
                  CHORD = START | BACK | L1 | R1 }; // Tsuki disconnects on this chord

struct Pad { // one physical controller, as its source just read it
  uint32_t device = 0; // never 0, and never reused while the plugin runs
  std::string key;     // recognizes a controller that comes back
  std::string name;
  uint32_t family = UnknownPad;
  M7PadV1 state{};
};

inline bool inUse(const M7PadV1 &s) {
  return s.buttons || s.lt > 60 || s.rt > 60 ||
         std::max({std::abs(int(s.lx)), std::abs(int(s.ly)), std::abs(int(s.rx)), std::abs(int(s.ry))}) > 16000;
}

class Players {
public:
  enum Order { OthersBeforeXbox, FirstConnected, FirstPressed };
  enum LeaveOut { Nobody, SpareXbox, AllXbox, AllPlayStation, AllNintendo };
  static constexpr int MAX = 16;
  Order order = OthersBeforeXbox;
  LeaveOut leaveOut = Nobody;
  std::vector<std::string> listed, off; // from the Gamepad UI's Controllers page, by key
  bool merge = false; // every controller plays as player one

  void update(const std::vector<Pad> &all) {
    std::vector<const Pad *> pads = wanted(all);
    for (Slot &slot : slots)
      if (slot.device && !find(pads, slot.device)) slot.device = 0; // keeps its key, so the controller can come back to it
    std::stable_sort(pads.begin(), pads.end(), [this](const Pad *a, const Pad *b) { return place(*a) < place(*b); });
    for (const Pad *pad : pads) {
      if (slotOf(pad->device) >= 0 || (order == FirstPressed && !inUse(pad->state))) continue;
      const int i = seat(*pad);
      if (i < 0) continue;
      slots[i].device = pad->device; slots[i].key = pad->key; slots[i].family = pad->family;
    }
    count = 0;
    std::fill(out, out + MAX, M7ControllerV1{});
    if (merge) mergeAll(pads);
    else for (int i = 0; i < MAX; ++i) {
      const Pad *pad = find(pads, slots[i].device);
      out[i].family = slots[i].family; // an empty first place still counts as a neutral controller
      if (pad) { out[i].state = pad->state; count = i + 1; }
    }
  }
  // Lower goes first when several controllers join at once
  size_t place(const Pad &pad) const {
    if (order == FirstPressed) return 0;
    const size_t at = size_t(std::find(listed.begin(), listed.end(), pad.key) - listed.begin());
    return at < listed.size() || order == FirstConnected || rank(&pad) ? at : at + 1;
  }
  bool leftOut(const std::vector<Pad> &all, uint32_t device) const { return !find(wanted(all), device); }
  // The controller behind this player, or 0. Merged, it is the one last used.
  uint32_t device(int player) const {
    return merge ? (player == 0 ? lead : 0) : player >= 0 && player < MAX ? slots[player].device : 0;
  }

  M7ControllerV1 out[MAX]{};
  int count = 0; // places to report, including empty ones between players

private:
  struct Slot { uint32_t device = 0; std::string key; uint32_t family = UnknownPad; } slots[MAX];
  uint32_t lead = 0;

  static const Pad *find(const std::vector<const Pad *> &pads, uint32_t device) {
    for (const Pad *pad : pads) if (device && pad->device == device) return pad;
    return nullptr;
  }
  static int rank(const Pad *pad) { return pad->family == PlayStationPad || pad->family == NintendoPad || pad->family == SteamPad; }
  int slotOf(uint32_t device) const {
    for (int i = 0; i < MAX; ++i) if (slots[i].device == device) return i;
    return -1;
  }
  int seat(const Pad &pad) const {
    for (int i = 0; i < MAX; ++i) if (!slots[i].device && !slots[i].key.empty() && slots[i].key == pad.key) return i;
    for (int i = 0; i < MAX; ++i) if (!slots[i].device) return i;
    return -1;
  }
  std::vector<const Pad *> wanted(const std::vector<Pad> &all) const {
    const bool other = std::any_of(all.begin(), all.end(), [&](const Pad &p) { return p.family != XboxPad && std::find(off.begin(), off.end(), p.key) == off.end(); });
    std::vector<const Pad *> pads;
    for (const Pad &p : all) {
      const bool out = (p.family == XboxPad && (leaveOut == AllXbox || (leaveOut == SpareXbox && other))) ||
                       (p.family == PlayStationPad && leaveOut == AllPlayStation) ||
                       (p.family == NintendoPad && leaveOut == AllNintendo) ||
                       std::find(off.begin(), off.end(), p.key) != off.end();
      if (!out) pads.push_back(&p);
    }
    return pads;
  }
  // The fork's rules: buttons add up, the trigger pressed further wins, and so
  // does the stick pushed further, always as a whole stick.
  void mergeAll(const std::vector<const Pad *> &pads) {
    struct State { const Pad *controller; short index, lsX, lsY, rsX, rsY; } states[MAX];
    int n = 0;
    bool chord = false;
    M7PadV1 sum{};
    const Pad *first = nullptr, *active = nullptr;
    for (int i = 0; i < MAX; ++i) {
      const Pad *pad = find(pads, slots[i].device);
      if (!pad) continue;
      const M7PadV1 &s = pad->state;
      if (!first) first = pad;
      if (inUse(s) && (!active || pad->device == lead)) active = pad;
      states[n++] = {pad, 0, s.lx, s.ly, s.rx, s.ry};
      sum.buttons |= s.buttons;
      sum.lt = std::max(sum.lt, s.lt); sum.rt = std::max(sum.rt, s.rt);
      chord |= (s.buttons & CHORD) == CHORD;
    }
    if (!n) { lead = 0; return; }
    const auto sticks = GamepadStickMerge::select(states, size_t(n), 0);
    sum.lx = sticks.left.x; sum.ly = sticks.left.y; sum.rx = sticks.right.x; sum.ry = sticks.right.y;
    // Two people holding half of the disconnect chord each didn't ask to leave.
    if (!chord && (sum.buttons & CHORD) == CHORD) sum.buttons &= ~uint32_t(START);
    if (active) lead = active->device;
    else if (!find(pads, lead)) lead = first->device;
    out[0].state = sum; out[0].family = first->family;
    count = 1;
  }
};
