#pragma once
// The display for test_linux.cpp, in its made-up time
#include <cmath>
#include <cstdint>

struct FakeDisplay {
  bool gamescope = true, readable = true; // the refresh times can be read
  bool vrr = false, limited = false, tearing = false;
  double periodUs = 1e6 / 60, phaseUs = 0;
  uint64_t lastShownUs = 0, shownCount = 0; // with VRR it refreshes when a frame comes
};
inline FakeDisplay display;

struct Gamescope {
  struct State { bool valid = false; uint32_t refreshHz = 0; bool vrr = false, limited = false, tearing = false; };
  static bool running() { return display.gamescope; }
  bool open() { return true; }
  State read(uint64_t) { return {true, uint32_t(std::lround(1e6 / display.periodUs)), display.vrr, display.limited, display.tearing}; }
};
struct Screen {
  struct Refresh { bool valid = false; uint64_t atUs = 0, number = 0; };
  Refresh last(uint64_t nowUs, uint32_t) {
    if (!display.readable) return {};
    if (display.vrr) return {display.shownCount > 0, display.lastShownUs, display.shownCount};
    const double n = std::floor((double(nowUs) - display.phaseUs) / display.periodUs);
    return {true, uint64_t(n * display.periodUs + display.phaseUs), uint64_t(n)};
  }
  double periodUs() const { return display.readable ? display.periodUs : 0; }
};
