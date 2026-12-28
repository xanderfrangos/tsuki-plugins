// Stands in for Tsuki's own pacing in the tests, where the plugin finds it as in
// Tsuki's folder. It wants every frame shown 1 ms after it was drawn, and counts
// what it is told.
#include <cstdio>
#include <cstring>
#include "fake_vrr.h"
#include "pacing_provider.h"
#include "provider_settings.h"
#ifdef _WIN32
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C" __attribute__((visibility("default")))
#endif

static FakeVrr seen;
static uint64_t plan(Policy *, const M7FrameMeta *, uint64_t, uint64_t now, int *) { ++seen.planned; return now + 1000; }
EXPORT FakeVrr *fake_vrr() { return &seen; }
EXPORT int m7_configure_pacing_v1(const M7SettingV1 *settings) { // as strict as Tsuki's
  if (!m7_setting(settings, "graph_line_width")) return -1;
  ++seen.configured;
  return 0;
}
EXPORT const M7PacingV1 *m7_get_pacing_v1() {
  static const M7PacingV1 table = [] {
    M7PacingV1 t{};
    t.version = 1; t.size = sizeof t;
    t.open = [](int, int, int, int, int, int fixed, const int32_t *) { ++seen.open; seen.fixed = fixed; return reinterpret_cast<Policy *>(&seen); };
    t.close = [](Policy *) { --seen.open; };
    t.reset = [](Policy *) { ++seen.reset; };
    t.plan = plan;
    t.plan_with_proposal = [](Policy *p, const M7FrameMeta *f, uint64_t decoded, uint64_t now, int *latched, const M7TimingProposalV1 *) { ++seen.proposed; return plan(p, f, decoded, now, latched); };
    t.prepared = [](Policy *, uint64_t, uint64_t) { ++seen.prepared; };
    t.commit = [](Policy *, uint64_t, uint64_t submitted, int, int, uint64_t scheduled) { ++seen.committed; seen.submittedUs = submitted; seen.scheduledUs = scheduled; };
    t.feedback = [](Policy *, uint64_t, uint64_t, uint32_t, uint32_t, uint64_t) { ++seen.feedback; };
    t.displayed = [](Policy *p, uint64_t, uint64_t, uint64_t) { ++seen.displayed; seen.strangers += p != reinterpret_cast<Policy *>(&seen); };
    t.disjoint = [](Policy *) {};
    t.capture_reader = [](Policy *, M7CaptureClockReader) {};
    t.capture_stats = [](Policy *, uint64_t, M7CaptureStats *) {};
    t.snapshot = [](Policy *, uint64_t, M7PolicyStats *, char *text, size_t size) { if (text) std::snprintf(text, size, "theirs"); };
    t.points = [](Policy *p, uint64_t, M7GraphFrame *, unsigned) { seen.strangers += p != reinterpret_cast<Policy *>(&seen); return 7u; };
    t.capture_graph = [](Policy *, uint64_t) -> const void * { return nullptr; };
    t.draw_graph = [](const void *, const M7GraphCanvas *) { return 0; };
    return t;
  }();
  return &table;
}
// Two of the functions that Tsuki finds by name
EXPORT uint64_t m7_vrr_playout_v1(uint64_t a, uint64_t b, uint64_t c) { return a * 100 + b * 10 + c; }
EXPORT uint64_t m7_vrr_deadline_v1(uint64_t a) { return a + 1; }
