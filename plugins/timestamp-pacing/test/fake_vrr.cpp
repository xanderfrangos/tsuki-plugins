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
static uint64_t plan(Policy *, const StreamingFrameMeta *, uint64_t, uint64_t now, int *) { ++seen.planned; return now + 1000; }
EXPORT FakeVrr *fake_vrr() { return &seen; }
EXPORT int streaming_configure_pacing_v1(const StreamingSettingV1 *settings) { // as strict as Tsuki's
  if (!streaming_setting(settings, "graph_line_width")) return -1;
  ++seen.configured;
  return 0;
}
EXPORT const StreamingPacingV1 *streaming_get_pacing_v1() {
  static const StreamingPacingV1 table = [] {
    StreamingPacingV1 t{};
    t.version = 1; t.size = sizeof t;
    t.open = [](int, int, int, int, int, int fixed, const int32_t *) { ++seen.open; seen.fixed = fixed; return reinterpret_cast<Policy *>(&seen); };
    t.close = [](Policy *) { --seen.open; };
    t.reset = [](Policy *) { ++seen.reset; };
    t.plan = plan;
    t.plan_with_proposal = [](Policy *p, const StreamingFrameMeta *f, uint64_t decoded, uint64_t now, int *latched, const StreamingTimingProposalV1 *) { ++seen.proposed; return plan(p, f, decoded, now, latched); };
    t.prepared = [](Policy *, uint64_t, uint64_t) { ++seen.prepared; };
    t.commit = [](Policy *, uint64_t, uint64_t submitted, int, int, uint64_t scheduled) { ++seen.committed; seen.submittedUs = submitted; seen.scheduledUs = scheduled; };
    t.feedback = [](Policy *, uint64_t, uint64_t, uint32_t, uint32_t, uint64_t) { ++seen.feedback; };
    t.displayed = [](Policy *p, uint64_t, uint64_t, uint64_t) { ++seen.displayed; seen.strangers += p != reinterpret_cast<Policy *>(&seen); };
    t.disjoint = [](Policy *) {};
    t.capture_reader = [](Policy *, StreamingCaptureClockReader) {};
    t.capture_stats = [](Policy *, uint64_t, StreamingCaptureStats *) {};
    t.snapshot = [](Policy *, uint64_t, StreamingPolicyStats *, char *text, size_t size) { if (text) std::snprintf(text, size, "theirs"); };
    t.points = [](Policy *p, uint64_t, StreamingGraphFrame *, unsigned) { seen.strangers += p != reinterpret_cast<Policy *>(&seen); return 7u; };
    t.capture_graph = [](Policy *, uint64_t) -> const void * { return nullptr; };
    t.draw_graph = [](const void *, const StreamingGraphCanvas *) { return 0; };
    return t;
  }();
  return &table;
}
// Two of the functions that Tsuki finds by name
EXPORT uint64_t streaming_vrr_playout_v1(uint64_t a, uint64_t b, uint64_t c) { return a * 100 + b * 10 + c; }
EXPORT uint64_t streaming_vrr_deadline_v1(uint64_t a) { return a + 1; }
