// Timestamp Pacing as a Tsuki plugin: shows each frame at a smoothed version of
// the time the host captured it. The timing rules are the fork's, unchanged, in
// fork/. This file connects them to Tsuki's video-pacing/1 contract.
//
// It runs in front of core.vrr (see support_provider.h). core.vrr still plans
// every frame, so its stats, graph and latency numbers keep working. Only the
// time that reaches the presenter is replaced, and only with V-Sync at a fixed
// refresh rate, or if chosen, with VRR and V-Sync off. In the other modes core.vrr
// decides alone: Ultra Low Latency picks its own times, and with both VRR and
// V-Sync off, Tsuki shows frames at once whatever a plugin says.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "pacing_provider.h"
#include "provider_settings.h"
#include "support_provider.h"
#include "streaming/video/ffmpeg-renderers/pacer/timestamppacingpolicy.h"
#include "live.h"
#include "timestamp_stats.h"

#define EXPORT extern "C" __declspec(dllexport)

namespace {
// The presenter gives up on a time more than 40 ms ahead and resets its pacing.
constexpr uint64_t MaximumHoldUs = 35000;
constexpr uint64_t MarginStepUs = 250, SmallestMarginUs = 1000;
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

struct Policy {
  const bool fits, fitsVrr, vsync; // the mode allows it, or only if VRR is chosen too
  bool active = false;
  const double refreshUs;
  const int fps;
  TimestampPacing::Policy timing;
  TimestampPacing::VblankGrid grid;
  TimestampPacing::PhaseLock phase;

  // Drawing, from the start of a frame's preparation until it can be shown.
  uint64_t drawUs = 500;
  // How long before its refresh a frame is handed over. Windows shows it at the
  // first refresh after that, so the margin stays under one refresh.
  uint64_t marginUs = 0;
  // How many refreshes after the planned one recent frames appeared. A constant
  // number only adds delay. A changing one is uneven.
  int8_t lags[64]{};
  unsigned lagCount = 0;
  uint64_t lastVblankUs = 0;
  // The wait before the previous Present. Tsuki decodes on the same thread, so
  // the next frame can be stuck behind it.
  uint64_t holdFromUs = 0, holdUntilUs = 0;
  struct Shown { uint64_t id, vblankUs; } shown[64]{};
  uint64_t plannedVblankUs = 0, plannedUs = 0;
  // G-Sync or FreeSync turned on in the driver keeps the screen in step with the
  // frames even when Tsuki's VRR setting is off. Then there is no fixed grid.
  uint64_t refreshSeenUs = 0;
  uint32_t refreshSeen = 0;
  int stretched = 0;
  bool follows = false;
  bool inTime = false; // it could be handed over its whole margin ahead
  uint64_t logAtUs = 0;
  uint32_t frames = 0, late = 0, repeats = 0, missed = 0;
  uint32_t settings = ~0u;
  uint64_t qualityAtUs = 0;
  TimestampFrame next{}; // on its way to the screen
  uint64_t decodedUs = 0, startedUs = 0; // when it was decoded, and when Tsuki began to draw it

  Policy(int fps, int refresh, bool vsync, bool fits, bool fitsVrr)
      : fits(fits), fitsVrr(fitsVrr), vsync(vsync && refresh > 1), refreshUs(1e6 / std::max(1, refresh)), fps(fps) {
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
    timing.configure(options, fps);
    grid.configure(refreshUs);
    phase.reset();
    lagCount = 0;
    refreshSeenUs = 0;
    stretched = 0;
    follows = false;
    marginUs = limitMargin(options.vsyncMarginUs);
    lastVblankUs = holdFromUs = holdUntilUs = plannedVblankUs = 0;
    std::memset(shown, 0, sizeof(shown));
  }

  uint64_t limitMargin(int64_t us) const {
    const int64_t most = int64_t(refreshUs * 0.8);
    return uint64_t(std::clamp<int64_t>(us, std::min<int64_t>(SmallestMarginUs, most), most));
  }

  uint64_t plan(const M7FrameMeta &frame, uint64_t decodedUs, uint64_t nowUs) {
    plannedVblankUs = 0;
    if (m7_generated(&frame)) return nowUs;
    // Time spent waiting for our own previous frame is not network or decoder
    // delay. Counting it would make the buffer pay for itself.
    uint64_t queuedUs = 0, ownUs = 0;
    if (frame.reassembled_us && frame.decode_submit_us > frame.reassembled_us) {
      queuedUs = frame.decode_submit_us - frame.reassembled_us;
      const uint64_t from = std::max(frame.reassembled_us, holdFromUs);
      const uint64_t until = std::min(frame.decode_submit_us, holdUntilUs);
      if (until > from) ownUs = until - from;
    }
    // Tsuki does not pass on the host's latency, but it leaves this estimate at
    // zero exactly when the host reported none. That marks a repeated frame.
    const uint32_t hostLatency = frame.modeled_lead_us;
    const auto d = timing.schedule((frame.tags[2] & 1) != 0, int32_t(frame.tags[0] & 0x7fffffff), frame.tags[1],
                                   decodedUs - ownUs, hostLatency, queuedUs - ownUs, drawUs);
    ++frames;
    next.buffer_us = uint32_t(d.bufferUs);
    next.lead_us = uint32_t(drawUs);
    if (d.paced) {
      next.flags |= TS_PACED | (d.reanchored ? TS_REANCHORED : 0) | (d.hostJerkValid ? TS_JERK : 0);
      next.lateness_us = uint32_t(std::min<uint64_t>(d.latenessUs, 1000000));
      next.correction_us = int32_t(std::lround(std::clamp(d.correctionUs, -1e6, 1e6)));
      next.host_jerk_us = uint32_t(std::lround(std::min(d.hostJerkUs, 1e6)));
    }
    if (!d.paced) {
      repeats += d.repeat;
      return nowUs;
    }
    if (d.targetUs < decodedUs - ownUs + drawUs) ++late;
    const uint64_t targetUs = std::min(d.targetUs, nowUs + MaximumHoldUs);
    if (!vsync || follows || !grid.valid(nowUs)) return targetUs;

    const uint64_t ownVblankUs = phase.assign(targetUs, grid);
    phase.update(targetUs, ownVblankUs, grid.periodUs(), timing.sourcePeriodUs());
    // Every frame Tsuki presents is shown, one per refresh. Two frames planned
    // for the same one would only wait in Windows' queue instead of here.
    uint64_t vblankUs = ownVblankUs;
    if (lastVblankUs && double(vblankUs) < double(lastVblankUs) + grid.periodUs() / 2)
      vblankUs = grid.atOrAfter(double(lastVblankUs) + grid.periodUs() / 2);
    // Too late for that refresh already: it will be shown at a later one.
    vblankUs = std::max(vblankUs, grid.atOrAfter(double(nowUs + drawUs)));
    inTime = vblankUs >= nowUs + drawUs + marginUs;
    next.flags |= TS_VBLANK;
    next.vblank_wait_us = int32_t(int64_t(vblankUs) - int64_t(targetUs));
    next.trim_us = int32_t(phase.trimUs());
    plannedVblankUs = vblankUs;
    return std::min(vblankUs - marginUs, nowUs + MaximumHoldUs);
  }

  void prepared(uint64_t startUs, uint64_t finishUs) {
    const uint64_t sampleUs = finishUs > startUs ? std::min<uint64_t>(finishUs - startUs, 8000) : 0;
    // Quick to follow a slow frame and slow to forget it, as in the fork.
    drawUs = sampleUs > drawUs ? drawUs + (sampleUs - drawUs) / 4 : drawUs - (drawUs - sampleUs) / 100;
    drawUs = std::max<uint64_t>(drawUs, 200);
    holdFromUs = finishUs;
  }
  void commit(uint64_t id, uint64_t submittedUs, bool ok) {
    holdUntilUs = submittedUs;
    if (!ok || !plannedVblankUs) return;
    shown[id % 64] = {id, inTime ? plannedVblankUs : 0};
    lastVblankUs = plannedVblankUs;
  }
  // A fixed screen counts a refresh every period. One that follows the frames
  // counts fewer, with longer gaps.
  void watchRefreshes(uint64_t refreshAtUs, uint32_t refresh) {
    const uint32_t counted = refresh - refreshSeen;
    if (refreshSeenUs && refreshAtUs > refreshSeenUs && counted && counted < 100) {
      const bool longer = double(refreshAtUs - refreshSeenUs) > (counted + 0.5) * refreshUs;
      stretched = std::clamp(stretched + (longer ? 1 : -1), 0, 32);
      const bool now = follows ? stretched > 8 : stretched >= 24;
      if (now != follows) {
        follows = now;
        grid.configure(refreshUs);
        phase.reset();
        lagCount = 0;
        lastVblankUs = 0;
        marginUs = limitMargin(options.vsyncMarginUs);
        std::memset(shown, 0, sizeof(shown));
      }
    }
    refreshSeenUs = refreshAtUs;
    refreshSeen = refresh;
  }
  // refreshAtUs is the time of refresh number syncRefresh.
  void feedback(uint64_t id, uint64_t refreshAtUs, uint32_t presentRefresh, uint32_t syncRefresh) {
    watchRefreshes(refreshAtUs, syncRefresh);
    if (follows) return;
    grid.observe(refreshAtUs);
    Shown &s = shown[id % 64];
    if (s.id != id || !s.vblankUs) return;
    const double displayUs = double(refreshAtUs) - double(int32_t(syncRefresh - presentRefresh)) * grid.periodUs();
    learnLag(int(std::lround((displayUs - double(s.vblankUs)) / grid.periodUs())));
    s = {};
  }
  void learnLag(int lag) {
    lag = std::clamp(lag, -8, 8);
    lags[lagCount++ % 64] = int8_t(lag);
    const unsigned n = std::min(lagCount, 64u);
    if (n < 16) return;
    unsigned seen[17]{}, usual = 8;
    for (unsigned i = 0; i < n; ++i) ++seen[lags[i] + 8];
    for (unsigned i = 0; i < 17; ++i) if (seen[i] > seen[usual]) usual = i;
    if (lag + 8 == int(usual)) return;
    ++missed;
    marginUs = limitMargin(int64_t(marginUs) + (lag + 8 > int(usual) ? int64_t(MarginStepUs) : -int64_t(MarginStepUs)));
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
  const TimestampPacingOptions defaults;
  TimestampPacingOptions o;
  o.enabled = true;
  const int smoothing[] = {TimestampPacingOptions::SmoothingOff, TimestampPacingOptions::SmoothingLight, TimestampPacingOptions::SmoothingStandard};
  o.smoothing = decltype(o.smoothing)(smoothing[live.pick("smoothing", {"Off", "Light", "Standard"}, 1)]);
  o.targetPerMille = live.number("target", defaults.targetPerMille);
  o.minBufferMs = live.number("min_buffer_ms", defaults.minBufferMs);
  o.maxBufferMs = live.number("max_buffer_ms", defaults.maxBufferMs);
  o.vsyncMarginUs = live.number("vsync_margin_us", defaults.vsyncMarginUs);
  options = o.resolved();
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
