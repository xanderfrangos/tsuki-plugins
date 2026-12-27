// The finished Linux plugin in Tsuki's own plugin loader, in front of a stand-in for
// core.vrr (fake_vrr.cpp).
//   timestamp-stack-test <plugin> <core.vrr>
#include <cstring>
#include <dlfcn.h>
#include "check.h"
#include "fake_vrr.h"
#include "pacing_provider.h"
#include "provider_settings.h"
#include "timestamp_stats.h"

// Private to the loader, sdk/plugins/native/pacing_loader.c
struct PacingLayer { const char *id, *version; const void *path; const M7SettingV1 *settings; uint32_t next, answers; };
extern "C" {
struct PacingStack;
PacingStack *ml_pacing_load(const PacingLayer *, uint32_t, char *, size_t);
void ml_pacing_free(PacingStack *);
const M7PacingV1 *ml_pacing_table(const PacingStack *);
uint32_t ml_pacing_off(const PacingStack *);
uint32_t ml_pacing_planner(const PacingStack *);
}
static const char *window = "x11";
extern "C" __attribute__((visibility("default"))) const char *SDL_GetCurrentVideoDriver() { return window; } // which the plugin asks

struct Seen { bool ours, moved, stats; };
static Seen play(char **files, const char *pacing) {
  Seen seen{};
  const M7SettingV1 settings[] = {{"pacing", pacing}, {"smoothing", "Light"}, {nullptr, nullptr}};
  const PacingLayer layers[] = {{"core.vrr.xanderfrangos.timestamp", "0.1.0", files[1], settings, 2, 1}, {"core.vrr", "1.9.7", files[2], nullptr, 0, 1}};
  char error[256] = "";
  PacingStack *stack = ml_pacing_load(layers, 2, error, sizeof error);
  check(stack && !*error, "loads");
  if (!stack) { std::printf("%s\n", error); return seen; }
  void *mine = dlopen(files[1], RTLD_NOW | RTLD_NOLOAD), *theirs = dlopen(files[2], RTLD_NOW | RTLD_NOLOAD);
  const auto stats = reinterpret_cast<TimestampStats *(*)()>(dlsym(mine, "tsuki_timestamp_stats_v2"));
  FakeVrr &behind = *reinterpret_cast<FakeVrr *(*)()>(dlsym(theirs, "fake_vrr"))();
  behind = {};
  const M7PacingV1 *table = ml_pacing_table(stack);
  const int32_t vrr[6] = {1, 1000, 9950, 120, 500, 1};
  Policy *p = table->open(60, 120, 1, 0, 1, 0, vrr);
  check(p && behind.open == 1, "both open");
  seen.ours = ml_pacing_planner(stack) == 0 && !ml_pacing_off(stack);
  uint64_t now = 5000000;
  for (uint32_t i = 1; p && i <= 200; ++i) {
    now += 16667;
    M7FrameMeta m{};
    m.tags[0] = i; m.tags[1] = i * 1500; m.tags[2] = 1; m.receive_us = now - 3000; m.reassembled_us = now - 2500; m.decode_submit_us = now - 2000; m.modeled_lead_us = 4000;
    int latched = 0;
    const uint64_t at = table->plan(p, &m, now, now, &latched);
    seen.moved |= at != now + 1000; // what the stand-in asks for
    table->prepared(p, now, now + 300);
    table->commit(p, i, now + 1000, 1, latched, at);
  }
  check(behind.planned == 200 && behind.prepared == 200 && behind.committed == 200, "Tsuki's own hears about every frame once");
  check(table->points(p, now, nullptr, 0) == 7, "what ours leaves out goes there");
  seen.stats = stats && stats()->count == 200;
  table->reset(p);
  check(behind.reset == 1, "is reset once");
  table->close(p);
  check(behind.open == 0 && !stats()->open, "both close");
  dlclose(mine); dlclose(theirs);
  ml_pacing_free(stack);
  return seen;
}

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  Seen s = play(argv, "true");
  check(s.ours && s.moved && s.stats, "times the frames");
  s = play(argv, "false");
  check(s.ours && !s.moved && s.stats, "turned off, Tsuki's times count");
  window = "wayland";
  s = play(argv, "true");
  check(!s.ours && !s.moved, "steps aside under Wayland");
  return finish("Timestamp Pacing in Tsuki's loader");
}
