// Prints what display_linux.h sees, for a few seconds. It only reads.
//   display-probe [seconds]
#include <time.h>
#include <algorithm>
#include "display_linux.h"

static uint64_t nowUs() { // the way Tsuki counts
  static timespec start{};
  timespec t;
  if (!start.tv_sec) { clock_gettime(CLOCK_MONOTONIC_RAW, &start); start.tv_sec -= 5; }
  clock_gettime(CLOCK_MONOTONIC_RAW, &t);
  return uint64_t(int64_t(t.tv_sec - start.tv_sec) * 1000000 + (t.tv_nsec - start.tv_nsec) / 1000);
}

int main(int argc, char **argv) {
  const double seconds = argc > 1 ? std::atof(argv[1]) : 3;
  Gamescope gamescope;
  Screen screen;
  std::printf("Gamescope is %s, its settings %s\n", Gamescope::running() ? "running" : "not named here", gamescope.open() ? "can be read" : "can't be read");
  const uint64_t from = nowUs();
  uint64_t first = 0, firstAt = 0, last = 0, lastAt = 0, slowest = 0, asked = 0;
  double shortest = 1e9, longest = 0, oldest = -1e9, newest = 1e9;
  Gamescope::State shown;
  bool any = false;
  while (nowUs() - from < seconds * 1e6) {
    const uint64_t before = nowUs();
    const auto state = gamescope.read(before);
    const auto r = screen.last(before, state.refreshHz);
    const uint64_t took = nowUs() - before;
    if (asked++ > 2) slowest = std::max(slowest, took);
    if (state.valid && (!any || state.refreshHz != shown.refreshHz || state.vrr != shown.vrr || state.limited != shown.limited || state.tearing != shown.tearing)) {
      std::printf("Gamescope: %u Hz, VRR %s, frame limit %s, tearing %s\n", state.refreshHz, state.vrr ? "in use" : "off", state.limited ? "on" : "off", state.tearing ? "allowed" : "off");
      shown = state; any = true;
    }
    if (r.valid) {
      if (!first) { first = r.number; firstAt = r.atUs; }
      if (last && r.number == last + 1) { shortest = std::min(shortest, double(r.atUs - lastAt)); longest = std::max(longest, double(r.atUs - lastAt)); }
      last = r.number; lastAt = r.atUs;
      oldest = std::max(oldest, double(before) - double(r.atUs));
      newest = std::min(newest, double(before) - double(r.atUs));
    }
    usleep(2000);
  }
  if (last > first) std::printf("Screen %u: %.3f Hz in its settings, %.3f Hz measured over %llu refreshes, %.0f to %.0f us apart. The last one was %.0f to %.0f us ago\n", screen.id(), 1e6 / screen.periodUs(),
                                1e6 * double(last - first) / double(lastAt - firstAt), (unsigned long long)(last - first), shortest, longest, newest, oldest);
  else std::printf("No refresh times: %s\n", screen.id() ? "the count stands still" : "no screen could be read");
  std::printf("Asking took up to %llu us\n", (unsigned long long)slowest);
  return 0;
}
