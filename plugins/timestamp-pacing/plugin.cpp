// Timestamp Pacing as a Tsuki plugin: shows each frame at a smoothed version of
// the time the host captured it. The timing rules are the fork's, unchanged, in
// fork/, and pacer.h uses them. This file connects that to Tsuki's
// video-pacing/1 contract on Windows. On Linux, linux.cpp does.
//
// It loads core.vrr and passes everything on to it. core.vrr still plans every
// frame, so its stats, graph and latency numbers keep working. Only the
// time that reaches the presenter is replaced, and only with V-Sync at a fixed
// refresh rate, or with VRR and V-Sync off. In the other modes core.vrr
// decides alone: Ultra Low Latency picks its own times, and with both VRR and
// V-Sync off, Tsuki shows frames at once whatever a plugin says.
#include <algorithm>
#include <cstdio>
#include <memory>
#include "core_vrr.h"
#include "pacer.h"
#include "settings.h"
#include "tell.h"

#define EXPORT TSUKI_EXPORT

namespace {
// The presenter gives up on a time more than 40 ms ahead and resets its pacing.
constexpr uint64_t MaximumHoldUs = 35000;
constexpr uint64_t LogEveryUs = 5000000;

CoreVrr core;
const StreamingPacingV1 *vrr; // its functions
Policy *behind;        // and its session
TimestampPacingOptions options;
bool pacing = true;
TimestampStats published;
LiveSettings live{"core.vrr.xanderfrangos.timestamp"};
void readSettings() {
  options = timestampOptions(live);
  pacing = live.on("pacing", true);
}

struct Stream : Pacer {
  const bool fits; // the mode allows it
  bool active = false;
  // The wait before the previous Present. Tsuki decodes on the same thread, so
  // the next frame can be stuck behind it.
  uint64_t holdFromUs = 0, holdUntilUs = 0;
  uint64_t logAtUs = 0;
  uint32_t settings = ~0u;
  uint64_t decodedUs = 0, startedUs = 0; // when it was decoded, and when Tsuki began to draw it

  Stream(int fps, int refresh, bool vsync, bool fits)
      : Pacer(options, fps, 1e6 / std::max(1, refresh), vsync && refresh > 1, MaximumHoldUs), fits(fits) {
    follow();
  }
  // Settings can change during the stream. The first frame after that starts over.
  void follow() {
    if (settings == live.version()) return;
    settings = live.version();
    readSettings();
    published.possible = fits;
    active = pacing && fits;
    published.active = active;
    std::fprintf(stderr, active ? "[timestamp] pacing %d FPS at %.0f Hz by the host's timestamps\n" :
                 "[timestamp] %d FPS at %.0f Hz: Tsuki's own pacing is used\n", fps, 1e6 / refreshUs);
    reset();
  }
  void reset() {
    Pacer::reset();
    holdFromUs = holdUntilUs = 0;
  }
  uint64_t plan(const StreamingFrameMeta &frame, uint64_t decodedUs, uint64_t nowUs) {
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
std::unique_ptr<Stream> ours; // Tsuki has one session at a time

Policy *start(int fps, int refresh, int adaptive, int scheduled, int vsync, int fixed, const int32_t *settings) {
  if (!(behind = vrr->open(fps, refresh, adaptive, scheduled, vsync, fixed, settings))) return nullptr;
  published = {};
  published.size = sizeof(published); published.open = 1;
  published.vsync = vsync != 0; published.vrr = adaptive != 0;
  const bool fits = !scheduled && (adaptive ? !vsync : vsync && (fixed & STREAMING_FIXED_PACING));
  try { ours = std::make_unique<Stream>(fps, refresh, vsync != 0, fits); }
  catch (...) { ours.reset(); }
  return behind; // so what isn't replaced below can go straight there
}
void finish(Policy *) {
  ours.reset();
  vrr->close(behind);
  behind = nullptr; published = {}; live.stop();
}
void reset(Policy *) {
  vrr->reset(behind);
  if (ours) ours->reset();
}

uint64_t decide(const StreamingFrameMeta *frame, uint64_t decoded, uint64_t now, uint64_t theirs) {
  Stream *const p = ours.get();
  if (!p) return theirs;
  p->follow();
  p->next = {};
  p->next.rtp = streaming_generated(frame) ? 0 : frame->tags[1];
  p->decodedUs = decoded; p->startedUs = now;
  if (!p->active) return theirs;
  p->log(now);
  const uint64_t at = p->plan(*frame, decoded, now);
  if (at > now) { p->next.flags |= TS_PLANNED; p->plannedUs = at; }
  return at;
}
uint64_t plan(Policy *, const StreamingFrameMeta *frame, uint64_t decoded, uint64_t now, int *latched) {
  return decide(frame, decoded, now, vrr->plan(behind, frame, decoded, now, latched));
}
uint64_t planWithProposal(Policy *, const StreamingFrameMeta *frame, uint64_t decoded, uint64_t now, int *latched,
                          const StreamingTimingProposalV1 *proposal) {
  return decide(frame, decoded, now, vrr->plan_with_proposal(behind, frame, decoded, now, latched, proposal));
}
void prepared(Policy *, uint64_t from, uint64_t until) {
  vrr->prepared(behind, from, until);
  Stream *const p = ours.get();
  if (!p) return;
  p->next.drawing_us = uint32_t(until > from ? std::min<uint64_t>(until - from, 1000000) : 0);
  p->startedUs = from;
  if (p->active) p->prepared(from, until);
}
void commit(Policy *, uint64_t id, uint64_t submitted, int ok, int latch, uint64_t scheduled) {
  vrr->commit(behind, id, submitted, ok, latch, scheduled);
  Stream *const p = ours.get();
  if (!p) return;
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
void feedback(Policy *, uint64_t id, uint64_t qpc, uint32_t present, uint32_t sync, uint64_t now) {
  vrr->feedback(behind, id, qpc, present, sync, now);
  if (ours && ours->active) ours->feedback(id, qpc, present, sync);
}
void disjoint(Policy *) {
  vrr->disjoint(behind);
  Stream *const p = ours.get();
  if (!p) return;
  p->grid.configure(p->refreshUs);
  p->phase.reset();
  p->lagCount = 0;
  p->lastVblankUs = 0;
  p->refreshSeenUs = 0;
}
void snapshot(Policy *, uint64_t now, StreamingPolicyStats *out, char *text, size_t size) {
  vrr->snapshot(behind, now, out, text, size);
  if (text) published.text_us = now;
  if (ours && ours->active && text && size)
    std::snprintf(text, size, "Timestamp pacing: %.2f ms buffer, %.1f FPS source\n", ours->timing.bufferUs() / 1000,
                  1e6 / ours->timing.sourcePeriodUs());
}
void captureReader(Policy *, StreamingCaptureClockReader read) { published.clock = read; vrr->capture_reader(behind, read); }
}
TSUKI_LIVE(live)

EXPORT const StreamingPacingV1 *streaming_get_pacing_v1() {
  static StreamingPacingV1 table{};
  static const StreamingPacingV1 *const chosen = []() -> const StreamingPacingV1 * {
    if (!(vrr = core.load())) return nullptr;
    table = core.copy();
    table.open = start;
    table.close = finish;
    table.reset = reset;
    table.plan = plan;
    if (streaming_pacing_has_proposal(vrr)) table.plan_with_proposal = planWithProposal;
    table.prepared = prepared;
    table.commit = commit;
    table.feedback = feedback;
    table.disjoint = disjoint;
    table.snapshot = snapshot;
    table.capture_reader = captureReader;
    table.detail = [](Policy *, StreamingPacingDetailV1 *out) -> int32_t { return lastFrame(published, out); };
    table.apply_setting = [](Policy *, const char *key, const char *value) -> int32_t { return applySetting(live, key, value); };
    return &table;
  }();
  return chosen;
}
EXPORT int streaming_configure_pacing_v1(const StreamingSettingV1 *settings) {
  if (!streaming_get_pacing_v1()) return -1;
  live.load(settings);
  return core.configure(CoreVrrSettings);
}
// For the other plugins. Use it on the presenter thread.
EXPORT TimestampStats *tsuki_timestamp_stats_v2() { return &published; }
