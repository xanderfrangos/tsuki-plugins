// The finished plugin in Tsuki's own plugin loader, with a stand-in for core.vrr
// (fake_vrr.cpp) in the folder where the plugin looks for Tsuki's.
//   timestamp-stack-test <plugin> <core.vrr>
#include <cstdlib>
#include <cstring>
#include <string>
#include "check.h"
#include "fake_vrr.h"
#include "look.h"
#include "pacing_provider.h"
#include "provider_settings.h"
#include "timestamp_stats.h"

// Private to the loader, sdk/plugins/native/pacing_loader.c
struct PacingLayer { const char *id, *version; const void *path; const StreamingSettingV1 *settings; uint32_t next, answers; };
extern "C" {
struct PacingStack;
PacingStack *ml_pacing_load(const PacingLayer *, uint32_t, char *, size_t);
void ml_pacing_free(PacingStack *);
const StreamingPacingV1 *ml_pacing_table(const PacingStack *);
uint32_t ml_pacing_off(const PacingStack *);
void *ml_pacing_lookup(void *, const char *);
}
#ifdef _WIN32
static FilePath pathOf(const char *s) { return FilePath(s, s + std::strlen(s)); }
static HMODULE open(const FilePath &file) { return LoadLibraryW(file.c_str()); }
static void *find(HMODULE m, const char *name) { return m ? reinterpret_cast<void *>(GetProcAddress(m, name)) : nullptr; }
static void close(HMODULE m) { FreeLibrary(m); }
constexpr int VrrAndVsync = 0; // the modes it times: VRR without V-Sync on Windows
#else
#include <dlfcn.h>
static FilePath pathOf(const char *s) { return s; }
static void *open(const FilePath &file) { return dlopen(file.c_str(), RTLD_NOW | RTLD_NOLOAD); }
static void *find(void *m, const char *name) { return m ? dlsym(m, name) : nullptr; }
static void close(void *m) { dlclose(m); }
constexpr int VrrAndVsync = 1;
static const char *window = "x11";
extern "C" __attribute__((visibility("default"))) const char *SDL_GetCurrentVideoDriver() { return window; } // which the plugin asks
#endif

struct Seen { bool moved, stats, text; };
static Seen play(char **files, const char *pacing, int vsync = VrrAndVsync) {
  Seen seen{};
  const FilePath plugin = pathOf(files[1]), vrr = pathOf(files[2]);
  const StreamingSettingV1 settings[] = {{"pacing", pacing}, {"smoothing", "Light"}, {nullptr, nullptr}};
  const PacingLayer layer = {"core.vrr.xanderfrangos.timestamp", "0.1.0", plugin.c_str(), settings, 0, 1};
  char error[256] = "";
  PacingStack *stack = ml_pacing_load(&layer, 1, error, sizeof error);
  check(stack && !*error && !ml_pacing_off(stack), "loads");
  if (!stack || *error) { std::printf("%s\n", error); return seen; }
  const auto mine = open(plugin), theirs = open(vrr);
  const auto stats = reinterpret_cast<TimestampStats *(*)()>(find(mine, "tsuki_timestamp_stats_v2"));
  const auto fake = reinterpret_cast<FakeVrr *(*)()>(find(theirs, "fake_vrr"));
  check(stats && fake, "loads Tsuki's own from its folder");
  if (!stats || !fake) return seen;
  FakeVrr &behind = *fake();
  check(behind.configured == 1, "gives it a setting it wants");
  behind = {};
  const StreamingPacingV1 *table = ml_pacing_table(stack);
  const int32_t options[6] = {1, 1000, 9950, 120, 500, 1};
  Policy *p = table->open(60, 120, 1, 0, vsync, STREAMING_FIXED_BUFFER_TIME, options);
  check(p && behind.open == 1 && behind.fixed == STREAMING_FIXED_BUFFER_TIME, "both open, with the same options");
  uint64_t now = 5000000;
  for (uint32_t i = 1; p && i <= 200; ++i) {
    now += 16667;
    StreamingFrameMeta m{};
    m.tags[0] = i; m.tags[1] = i * 1500; m.tags[2] = 1; m.receive_us = now - 3000; m.reassembled_us = now - 2500; m.decode_submit_us = now - 2000; m.modeled_lead_us = 4000;
    int latched = 0;
    const uint64_t at = table->plan(p, &m, now, now, &latched);
    seen.moved |= at != now + 1000; // what the stand-in asks for
    table->prepared(p, now, now + 300);
    table->commit(p, i, now + 1000, 1, latched, at);
    table->feedback(p, i, now, i, i, now);
    table->displayed(p, i, now, now);
  }
  check(behind.planned == 200 && behind.prepared == 200 && behind.committed == 200, "Tsuki's own hears about every frame once");
  check(behind.feedback == 200 && behind.displayed == 200, "and when it was shown");
  StreamingPacingDetailV1 last{};
  check(streaming_pacing_has_detail(table) && table->detail(p, &last) == (stats()->count ? 1 : 0), "tells Tsuki about the last frame");
  if (stats()->count) check(last.id == 200 && last.submitted_us == now + 1000 && last.drawing_us == 300 && last.flags & STREAMING_DETAIL_QUEUE && !(last.flags & ~1023u) && std::abs(last.error_us) <= 1000000 &&
        !(last.flags & STREAMING_DETAIL_ACTIVE) == !stats()->active, "with its times");
  check(streaming_pacing_has_apply_setting(table) && table->apply_setting(p, "smoothing", "Off") == 1 && table->apply_setting(p, "colour", "red") == 0, "Tsuki can change its settings, and only those");
  check(table->points(p, now, nullptr, 0) == 7 && !behind.strangers, "what ours leaves out goes there");
  char text[128] = "";
  StreamingPolicyStats numbers{};
  table->snapshot(p, now, &numbers, text, sizeof text);
  seen.text = !std::strncmp(text, "Timestamp pacing:", 17);
  seen.stats = stats()->count == 200;
  table->reset(p);
  check(behind.reset == 1, "is reset once");
  table->close(p);
  check(behind.open == 0 && !stats()->open, "both close");
#ifndef _WIN32
  const auto playout = reinterpret_cast<uint64_t (*)(uint64_t, uint64_t, uint64_t)>(ml_pacing_lookup(stack, "streaming_vrr_playout_v1"));
  check(playout && playout(1, 2, 3) == 123, "Tsuki finds its functions for Wayland");
#endif
  close(mine); close(theirs);
  ml_pacing_free(stack);
  return seen;
}

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  Seen s = play(argv, "true");
  check(s.moved && s.stats && s.text, "times the frames");
  s = play(argv, "false");
  check(!s.moved && s.stats && !s.text, "turned off, Tsuki's times count");
#ifdef _WIN32
  s = play(argv, "true", 1);
  check(!s.moved && !s.text, "leaves VRR with V-Sync to Tsuki");
#else
  window = "wayland";
  s = play(argv, "true");
  check(!s.moved && !s.stats && !s.text, "leaves Wayland to Tsuki");
#endif
  return finish("Timestamp Pacing in Tsuki's loader");
}
