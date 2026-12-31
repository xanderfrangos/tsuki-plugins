// Decides which physical controller is which player. No SDL or Tsuki calls in
// here, so test_players.cpp can check it on its own.
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>
#include "media_provider.h"

enum Family : uint32_t { UnknownPad, XboxPad, PlayStationPad, NintendoPad };
enum : uint32_t { START = 0x0010, BACK = 0x0020, L1 = 0x0100, R1 = 0x0200, GUIDE = 0x0400,
                  CHORD = START | BACK | L1 | R1 }; // Tsuki disconnects on this chord

struct Pad { // one physical controller, as its source just read it
  uint32_t device = 0; // never 0, and never reused while the plugin runs
  std::string key;     // recognizes a controller that comes back
  std::string name;
  uint32_t family = UnknownPad;
  StreamingPadV1 state{};
};

class Players {
public:
  static constexpr int MAX = 16;
  std::vector<std::string> listed, off; // from the Gamepad UI's Controllers page, by key
  bool asGiven = false; // Tsuki's sandbox has them in the order the user chose

  void update(const std::vector<Pad> &all) {
    std::vector<const Pad *> pads = wanted(all);
    for (Slot &slot : slots)
      if (slot.device && !find(pads, slot.device)) slot.device = 0; // keeps its key, so the controller can come back to it
    std::stable_sort(pads.begin(), pads.end(), [this](const Pad *a, const Pad *b) { return place(*a) < place(*b); });
    for (const Pad *pad : pads) {
      if (slotOf(pad->device) >= 0) continue;
      const int i = seat(*pad);
      if (i < 0) continue;
      slots[i].device = pad->device; slots[i].key = pad->key; slots[i].family = pad->family;
    }
    count = 0;
    std::fill(out, out + MAX, StreamingControllerV1{});
    for (int i = 0; i < MAX; ++i) {
      const Pad *pad = find(pads, slots[i].device);
      out[i].family = slots[i].family; // an empty first place still counts as a neutral controller
      if (pad) { out[i].state = pad->state; count = i + 1; }
    }
  }
  // Lower goes first when several controllers join at once: the page's order,
  // then PlayStation and Nintendo, then the rest
  size_t place(const Pad &pad) const {
    if (asGiven) return 0;
    const size_t at = size_t(std::find(listed.begin(), listed.end(), pad.key) - listed.begin());
    return at < listed.size() || pad.family == PlayStationPad || pad.family == NintendoPad ? at : at + 1;
  }
  uint32_t device(int player) const { return player >= 0 && player < MAX ? slots[player].device : 0; } // 0 without a controller

  StreamingControllerV1 out[MAX]{};
  int count = 0; // places to report, including empty ones between players

private:
  struct Slot { uint32_t device = 0; std::string key; uint32_t family = UnknownPad; } slots[MAX];

  static const Pad *find(const std::vector<const Pad *> &pads, uint32_t device) {
    for (const Pad *pad : pads) if (device && pad->device == device) return pad;
    return nullptr;
  }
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
    std::vector<const Pad *> pads;
    for (const Pad &p : all) if (std::find(off.begin(), off.end(), p.key) == off.end()) pads.push_back(&p);
    return pads;
  }
};
