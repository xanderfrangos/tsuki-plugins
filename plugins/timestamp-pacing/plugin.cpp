// Timestamp Pacing as a Tsuki plugin: shows each frame at a smoothed version of
// the time the host captured it. The timing rules are the fork's, unchanged, in
// fork/, and pacer.h uses them. This file connects that to Tsuki's
// video-pacing/1 contract. On Linux, linux.cpp does.
//
// It runs in front of core.vrr (see support_provider.h). core.vrr still plans
// every frame, so its stats, graph and latency numbers keep working. Only the
// time that reaches the presenter is replaced, and only with V-Sync at a fixed
// refresh rate, or if chosen, with VRR and V-Sync off. In the other modes core.vrr
// decides alone: Ultra Low Latency picks its own times, and with both VRR and
// V-Sync off, Tsuki shows frames at once whatever a plugin says.
#include <algorithm>
#include <cstdio>
#include "pacing_provider.h"
#include "provider_settings.h"
#include "support_provider.h"
#include "pacer.h"
#include "settings.h"

#define EXPORT TSUKI_EXPORT

namespace {
// The presenter gives up on a time more than 40 ms ahead and resets its pacing.
constexpr uint64_t MaximumHoldUs = 35000;
constexpr uint64_t LogEveryUs = 5000000;

const M7PacingV1 *vrr;
Policy *behind; // core.vrr's session, which outlives ours
TimestampPacingOptions options;
bool pacing = true, alsoVrr;
TimestampStats published;
LiveSettings live{"core.vrr.xanderfrangos.timestamp"};
void readSettings();
}
TSUKI_LIVE(live)

struct Policy : Pacer {
  const bool fits, fitsVrr; // the mode allows it, or only if VRR is chosen too
  bool active = false;
  // The wait before the previous Present. Tsuki decodes on the same thread, so
  // the next frame can be stuck behind it.
  uint64_t holdFromUs = 0, holdUntilUs = 0;
  uint64_t logAtUs = 0;
  uint32_t settings = ~0u;
  uint64_t qualityAtUs = 0;
  uint64_t decodedUs = 0, startedUs = 0; // when it was decoded, and when Tsuki began to draw it

  Policy(int fps, int refresh, bool vsync, bool fits, bool fitsVrr)
      : Pacer(options, fps, 1e6 / std::max(1, refresh), vsync && refresh > 1, MaximumHoldUs), fits(fits), fitsVrr(fitsVrr) {
    follow();
  }
  // Settings can change during the stream. The first frame after that starts over.
  void follow() {
    if (settings == live.version()) return;
    settings = live.version();
    readSettings();
    published.possible = fits || (fitsVrr && alsoVrr);
    active = pacing && published.possible;
    published.active = active;
    std::fprintf(stderr, active ? "[timestamp] pacing %d FPS at %.0f Hz by the host's timestamps\n" :
                 "[timestamp] %d FPS at %.0f Hz: Tsuki's own pacing is used\n", fps, 1e6 / refreshUs);
    reset();
  }
  void reset() {
    Pacer::reset();
    holdFromUs = holdUntilUs = 0;
  }
  uint64_t plan(const M7FrameMeta &frame, uint64_t decodedUs, uint64_t nowUs) {
    const uint64_t from = std::max(frame.reassembled_us, holdFromUs), until = std::min(frame.decode_submit_us, holdUntilUs);
    return Pacer::plan(frame, decodedUs, nowUs, frame.reassembled_us && until > from ? until - from : 0);
  }
  void prepared(uint64_t startUs, uint64_t finishUs) {
    drew(finishUs > startUs ? finishUs - startUs : 0);
    holdFromUs = finishUs;
  }
  void commit(uint64_t id, uint64_t submittedUs, bool ok) {
    holdUntilUs = submittedUs;
    if (ok) Pacer::commit(id);
  }
  void log(uint64_t nowUs) {
    if (!logAtUs) logAtUs = nowUs + LogEveryUs;
    if (nowUs < logAtUs || !frames) return;
    logAtUs = nowUs + LogEveryUs;
    std::fprintf(stderr, "[timestamp] %.1f FPS source, buffer %.1f ms, late %.1f%%, repeats %u, missed refreshes %u, margin %.1f ms, %s\n",
                 1e6 / timing.sourcePeriodUs(), timing.bufferUs() / 1000, 100. * late / frames, repeats, missed,
                 marginUs / 1000., !vsync ? "V-Sync off" : follows ? "the screen follows the frames" : grid.valid(nowUs) ? "on the refresh grid" : "no refresh grid");
    frames = late = repeats = missed = 0;
  }
};

namespace {
Policy *start(int fps, int refresh, int adaptive, int scheduled, int vsync, int fixed, const int32_t *) {
  if (!vrr) return nullptr; // needs core.vrr for everything but the timing
  published = {};
  published.size = sizeof(published); published.open = 1;
  published.vsync = vsync != 0; published.vrr = adaptive != 0;
  try { return new Policy(fps, refresh, vsync != 0, !scheduled && !adaptive && vsync && (fixed & M7_FIXED_PACING), !scheduled && adaptive && !vsync); }
  catch (...) { return nullptr; }
}
void finish(Policy *p) { delete p; vrr = nullptr; behind = nullptr; published = {}; live.stop(); }
void reset(Policy *p) { p->reset(); } // the host resets core.vrr itself

uint64_t decide(Policy *p, const M7FrameMeta *frame, uint64_t decoded, uint64_t now, uint64_t theirs) {
  p->follow();
  p->next = {};
  p->next.rtp = m7_generated(frame) ? 0 : frame->tags[1];
  p->decodedUs = decoded; p->startedUs = now;
  if (published.vrr && published.want_quality && now >= p->qualityAtUs) {
    p->qualityAtUs = now + 500000;
    M7PolicyStats s{};
    vrr->snapshot(behind, now, &s, nullptr, 0);
    if (s.evaluated_us) { published.quality_ppm = uint32_t(std::min<uint64_t>(s.quality_ppm, 1000000)); ++published.qualities; }
  }
  if (!p->active) return theirs;
  p->log(now);
  const uint64_t ours = p->plan(*frame, decoded, now);
  if (ours > now) { p->next.flags |= TS_PLANNED; p->plannedUs = ours; }
  return ours;
}
uint64_t plan(Policy *p, const M7FrameMeta *frame, uint64_t decoded, uint64_t now, int *latched) {
  return decide(p, frame, decoded, now, vrr->plan(behind, frame, decoded, now, latched));
}
uint64_t planWithProposal(Policy *p, const M7FrameMeta *frame, uint64_t decoded, uint64_t now, int *latched,
                          const M7TimingProposalV1 *proposal) {
  if (!m7_pacing_has_proposal(vrr)) return plan(p, frame, decoded, now, latched);
  return decide(p, frame, decoded, now, vrr->plan_with_proposal(behind, frame, decoded, now, latched, proposal));
}
void prepared(Policy *p, uint64_t from, uint64_t until) {
  vrr->prepared(behind, from, until);
  p->next.drawing_us = uint32_t(until > from ? std::min<uint64_t>(until - from, 1000000) : 0);
  p->startedUs = from;
  if (p->active) p->prepared(from, until);
}
void commit(Policy *p, uint64_t id, uint64_t submitted, int ok, int latch, uint64_t scheduled) {
  vrr->commit(behind, id, submitted, ok, latch, scheduled);
  if (ok) {
    p->next.id = id; p->next.submitted_us = submitted;
    p->next.error_us = int32_t(int64_t(submitted) - int64_t(p->plannedUs));
    published.recent[published.count % 64] = p->next;
    // With a scheduled time, Tsuki's stats count the wait before handing a frame
    // over as queue time. Without one, that wait is part of the render time.
    const uint64_t drawnUs = p->startedUs + p->next.drawing_us, heldUs = scheduled && submitted > drawnUs ? submitted - drawnUs : 0;
    published.queue_us[published.count % 64] = uint32_t(std::min<uint64_t>((p->startedUs > p->decodedUs ? p->startedUs - p->decodedUs : 0) + heldUs, 1000000));
    ++published.count;
  }
  if (p->active) p->commit(id, submitted, ok != 0);
}
void feedback(Policy *p, uint64_t id, uint64_t qpc, uint32_t present, uint32_t sync, uint64_t now) {
  vrr->feedback(behind, id, qpc, present, sync, now);
  if (p->active) p->feedback(id, qpc, present, sync);
}
void disjoint(Policy *p) {
  vrr->disjoint(behind);
  p->grid.configure(p->refreshUs);
  p->phase.reset();
  p->lagCount = 0;
  p->lastVblankUs = 0;
  p->refreshSeenUs = 0;
}
void snapshot(Policy *p, uint64_t now, M7PolicyStats *out, char *text, size_t size) {
  vrr->snapshot(behind, now, out, text, size);
  if (text) published.text_us = now;
  if (p->active && text && size)
    std::snprintf(text, size, "Timestamp pacing: %.2f ms buffer, %.1f FPS source\n", p->timing.bufferUs() / 1000,
                  1e6 / p->timing.sourcePeriodUs());
}

void captureReader(Policy *, M7CaptureClockReader read) { published.clock = read; vrr->capture_reader(behind, read); }

void readSettings() {
  options = timestampOptions(live);
  pacing = live.on("pacing", true);
  alsoVrr = live.on("vrr_vsync_off", false);
}
}

EXPORT int32_t m7_support_v1(const char *, const M7SupportedV1 *next, uint32_t count) {
  const M7SupportedV1 *core = m7_supported(next, count, 0);
  vrr = core ? static_cast<const M7PacingV1 *>(core->table) : nullptr;
  behind = core ? static_cast<Policy *>(core->context) : nullptr;
  return vrr && behind ? 0 : -1;
}
EXPORT int m7_configure_pacing_v1(const M7SettingV1 *settings) { live.load(settings); return 0; }
EXPORT const M7PacingV1 *m7_get_pacing_v1() {
  // What is left out goes straight to core.vrr.
  static M7PacingV1 table{};
  table.version = 1;
  table.size = sizeof(table);
  table.open = start;
  table.close = finish;
  table.reset = reset;
  table.plan = plan;
  table.plan_with_proposal = planWithProposal;
  table.prepared = prepared;
  table.commit = commit;
  table.feedback = feedback;
  table.disjoint = disjoint;
  table.snapshot = snapshot;
  table.capture_reader = captureReader;
  return &table;
}
// For the other plugins. Use it on the presenter thread.
EXPORT TimestampStats *tsuki_timestamp_stats_v2() { return &published; }
