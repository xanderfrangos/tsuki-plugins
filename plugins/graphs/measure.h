// What is measured and how it becomes ten points a second. No threads and no
// Tsuki calls, so test_graphs.cpp can feed it fixed input. The rules follow the
// fork's statsgraphs.cpp, pacertelemetry.h and ffmpeg.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <deque>
#include <mutex>
#include "session_hooks.h"
#include "audio_stats.h"
#include "timestamp_stats.h"
#include "settings/vrrtimingoptions.h"
#include "streaming/video/incomingframetiming.h"
#include "streaming/video/presentationlateness.h"

enum GraphId {
  IncomingFrametime, Bandwidth, NetworkLatency, NetworkJitter, NetworkDrops, RenderingFrametime, HostLatency, Reassembly,
  QueueDepth, ClientDrops, DecodingFrametime, DecodingTime, RenderingTime, IncomingSmoothness, VrrSmoothness, AudioBuffer,
  AudioTrouble, AudioDevice, Lateness, PacingBuffer, PresentedSmoothness, ScheduleError, SmoothingShift, VblankWait,
  ReleaseToPresent, CaptureToDisplay, FrameQueue, GRAPH_COUNT
};
// What the capture latency ends with, which Tsuki names it after: the frame was
// handed to Windows, a refresh it was matched to, or the time it was shown.
// With V-Sync at a fixed rate, Tsuki waits for one of the last two.
enum class CaptureEnd : uint8_t { Waiting, Submit, Present, Render };

struct Span { // the values within one tenth of a second
  int count = 0;
  double sum = 0;
  float low = 0, high = 0;
  void add(double v) {
    low = count ? std::min(low, float(v)) : float(v);
    high = count ? std::max(high, float(v)) : float(v);
    sum += v; ++count;
  }
};
struct Value { // one plotted point, with how far single frames strayed
  float mean = 0, low = 0, high = 0;
  bool has = false; // false until there was a first measurement
};
struct Point {
  Value main[GRAPH_COUNT];
  float second[GRAPH_COUNT] = {};
  bool estimated = false; // the host sent no capture time, so the start is an estimate
  CaptureEnd end = CaptureEnd::Present;
};

// Written by Tsuki's stream worker and the presenter, read by the painter.
class Feed {
public:
  void start() { hold h(lock); fresh(); streaming = true; }
  void stop() { hold h(lock); fresh(); streaming = false; }
  // How frames are shown. chosen has the VRR history and tolerance: Tsuki scores
  // the host's pacing with them, or over 20 seconds without VRR.
  void mode(bool vsync, bool vrr, const VrrTimingOptions &chosen) {
    hold h(lock);
    if (fixed != (vsync && !vrr)) { fixed = !fixed; if (!displayedUs) end = nothingYet(); }
    const VrrTimingOptions o = vrr ? chosen.resolved(0) : WithoutVrr;
    if (o.historySeconds == scoring.historySeconds && o.toleranceUs == scoring.toleranceUs) return;
    scoring = o; smoothness = score();
  }

  void arrival(const M7ArrivalV1 &a) {
    hold h(lock);
    assembled(a.assembled_us);
    videoBytes += a.bytes;
    gauge[NetworkLatency] = float(a.rtt_ms); gauge[NetworkJitter] = float(a.variance_ms); haveNetwork = true;
    if (a.first_us && a.assembled_us >= a.first_us) spans[Reassembly].add((a.assembled_us - a.first_us) / 1000.0);
    smoothness.observe(a.frame, a.rtp);
    rtts[a.frame % 64] = {a.frame, a.rtt_ms};
  }
  void decode(const M7DecodedV1 &d) {
    hold h(lock);
    if (!d.output_us) return;
    if (d.submitted_us && d.output_us >= d.submitted_us) spans[DecodingTime].add((d.output_us - d.submitted_us) / 1000.0);
    if (decodedUs && d.output_us > decodedUs) spans[DecodingFrametime].add((d.output_us - decodedUs) / 1000.0);
    decodedUs = d.output_us;
    outputs[d.frame % 64] = {d.frame, d.output_us};
    undecided.push_back(d.frame);
    if (undecided.size() > 64) undecided.pop_front();
  }
  void counters(const M7CountersV1 &c) {
    hold h(lock);
    if (!counted) last = c;
    now = c; counted = true;
  }
  void gap() { hold h(lock); assembledUs = decodedUs = 0; } // some reports are missing
  void presentation(const M7PresentationV1 &p) {
    hold h(lock);
    switch (p.kind) {
      case M7_SUBMISSION:
        // Decoded frames that a newer one replaced, or that weren't accepted.
        // One that was drawn had a report, which got lost.
        for (; !undecided.empty() && int32_t(undecided.front() - p.frame) < 0; undecided.pop_front())
          pacingDrops += drawnFrames[undecided.front() % 64] != undecided.front();
        if (!undecided.empty() && undecided.front() == p.frame) undecided.pop_front();
        pacingDrops += !p.accepted;
        break;
      case M7_PRESENT_CALL: {
        Shot &s = shot(p.id);
        if (p.observed_us >= p.time_us) { s.callUs = uint32_t(std::min<uint64_t>(p.observed_us - p.time_us, 1000000)); s.haveCall = true; }
        presented(s, p.time_us);
        break;
      }
      case M7_DISPLAY: composed = true; displayed(p.id, p.time_us, CaptureEnd::Render); break;
      case M7_REFRESH: { // a time, which refresh it belongs to, and which one showed the picture
        composed = false;
        const uint32_t passed = p.sync_refresh - refresh;
        if (refreshUs && p.time_us > refreshUs && passed && passed < 1000) refreshPeriod = double(p.time_us - refreshUs) / passed;
        const int32_t behind = int32_t(p.sync_refresh - p.present_refresh);
        if (refreshPeriod > 0 || !behind) displayed(p.id, uint64_t(double(p.time_us) - behind * refreshPeriod), CaptureEnd::Present);
        refresh = p.sync_refresh; refreshUs = p.time_us;
        break;
      }
      case M7_DISJOINT: refreshUs = 0; refreshPeriod = 0; break;
    }
  }

  // From the presenter, once per picture. pacing may be null.
  void drawing(uint64_t id, const M7FrameMeta &m, uint64_t nowUs, TimestampStats *pacing) {
    hold h(lock);
    if (pacing && pacing->open) {
      const uint32_t fresh = std::min(pacing->count - paced, 63u);
      const bool queue = pacing->size >= sizeof(TimestampStats);
      for (uint32_t i = fresh; i; --i) {
        const uint32_t at = (pacing->count - i) % 64;
        handed(pacing->recent[at]);
        if (queue) { Shot &s = shot(pacing->recent[at].id); s.queueUs = pacing->queue_us[at]; s.haveQueue = true; }
      }
      paced = pacing->count;
      if (pacing->qualities != qualities) { qualities = pacing->qualities; gauge[VrrSmoothness] = pacing->quality_ppm / 10000.0f; haveVrr = pacing->vrr != 0; }
    }
    if (id == drawnId) return; // the same picture again
    drawnId = id;
    settle();
    Shot &s = shot(id);
    s.drawnUs = nowUs;
    if (m7_generated(&m)) return;
    s.rtp = m.tags[1]; s.frame = m.tags[0]; s.real = true;
    drawnFrames[s.frame % 64] = s.frame;
    if (!streaming && m.tags[0] != shownFrame) { shownFrame = m.tags[0]; assembled(m.reassembled_us); } // Tsuki's demo clip has no session
    M7CaptureClock clock;
    const uint64_t receivedUs = m.receive_us ? m.receive_us : m.reassembled_us;
    if (m.capture_host_us && pacing && pacing->clock && pacing->clock(m.capture_host_us, &clock)) { s.capturedUs = uint64_t(int64_t(m.capture_host_us) + clock.offset_us); s.measured = true; }
    else if (m.modeled_lead_us && receivedUs > m.modeled_lead_us) s.capturedUs = receivedUs - m.modeled_lead_us;
    // Tsuki's estimate is half the round trip plus the time the host reported.
    const Rtt &r = rtts[m.tags[0] % 64];
    if (m.modeled_lead_us && r.frame == m.tags[0] && m.modeled_lead_us >= r.ms * 500) spans[HostLatency].add((m.modeled_lead_us - r.ms * 500) / 1000.0);
  }

  Point take(double seconds) { // the time since the last call
    hold h(lock);
    listen();
    Point p;
    for (int id : {IncomingFrametime, RenderingFrametime, DecodingFrametime, HostLatency, Reassembly, DecodingTime, RenderingTime, Lateness, CaptureToDisplay,
                   PresentedSmoothness, ScheduleError, SmoothingShift, VblankWait, ReleaseToPresent, PacingBuffer, AudioBuffer, AudioDevice, FrameQueue}) {
      const Span &s = spans[id];
      Value &v = p.main[id];
      if (s.count) v = {float(s.sum / s.count), s.low, s.high, true};
      else {
        // Without a frame the time so far is the least the next one can take,
        // which shows as a spike. The rest keep their last value.
        v = before.main[id];
        const bool interval = id == IncomingFrametime || id == RenderingFrametime || id == DecodingFrametime || id == AudioDevice;
        v.mean = v.low = v.high = interval && v.has ? float(seconds * 1000) : v.mean;
      }
      spans[id] = Span();
    }
    auto one = [&](int id, float f, bool has) { if (has) p.main[id] = {f, f, f, true}; };
    if (counted && seconds > 0) {
      one(Bandwidth, float(since(now.wire_bytes, last.wire_bytes) * 8 / seconds / 1e6), true);
      p.second[Bandwidth] = float((videoBytes - lastVideoBytes) * 8 / seconds / 1e6);
      one(NetworkDrops, float(since(now.frames_lost, last.frames_lost)), true);
      one(ClientDrops, float(pacingDrops), true);
      one(QueueDepth, float(now.queue_depth), true);
      last = now; lastVideoBytes = videoBytes;
    }
    one(NetworkLatency, gauge[NetworkLatency], haveNetwork); one(NetworkJitter, gauge[NetworkJitter], haveNetwork);
    if (haveNetwork) if (const auto score = smoothness.score()) one(IncomingSmoothness, float(*score), true);
    one(VrrSmoothness, gauge[VrrSmoothness], haveVrr);
    p.second[PacingBuffer] = gauge[PacingBuffer]; p.second[VblankWait] = gauge[VblankWait]; p.second[ReleaseToPresent] = gauge[ReleaseToPresent];
    p.second[PresentedSmoothness] = hostJerk.count ? float(hostJerk.sum / hostJerk.count) : before.second[PresentedSmoothness];
    p.second[SmoothingShift] = float(reanchors);
    p.estimated = estimated; p.end = end;
    if (end == CaptureEnd::Waiting) p.main[CaptureToDisplay].has = false;
    if (audio.stats) {
      one(AudioTrouble, float(underruns + refusals), true);
      p.second[AudioTrouble] = float(underruns); p.second[AudioBuffer] = float(audio.stats->target_ms); p.second[AudioDevice] = request.count ? float(request.sum / request.count) : before.second[AudioDevice];
    }
    hostJerk = request = Span(); reanchors = underruns = refusals = pacingDrops = 0;
    return before = p;
  }

  AudioStatsMap audio; // opened by the painter once sound plays

private:
  using hold = std::lock_guard<std::mutex>;
  static constexpr VrrTimingOptions WithoutVrr{0, 0, 20, 500};
  static constexpr uint64_t DisplayFreshUs = 2000000; // as in Tsuki's stats
  struct Rtt { uint32_t frame, ms; };
  struct Output { uint32_t frame; uint64_t us; };
  struct Shot { // one picture on its way to the screen
    uint64_t id = 0, drawnUs = 0, submittedUs = 0, capturedUs = 0;
    uint32_t rtp = 0, frame = 0, callUs = 0, drawingUs = 0, queueUs = 0;
    bool real = false, measured = false, haveCall = false, haveDrawing = false, haveQueue = false, timed = false, shown = false;
  };
  std::mutex lock;
  bool streaming = false, counted = false, haveNetwork = false, haveVrr = false, estimated = false, fixed = false, composed = false;
  CaptureEnd end = CaptureEnd::Present;
  Span spans[GRAPH_COUNT], hostJerk, request;
  float gauge[GRAPH_COUNT] = {};
  Point before;
  uint64_t assembledUs = 0, decodedUs = 0, videoBytes = 0, lastVideoBytes = 0, drawnId = ~0ull, displayedUs = 0;
  uint32_t shownFrame = 0, paced = 0, qualities = 0, reanchors = 0, underruns = 0, refusals = 0, pacingDrops = 0;
  uint32_t requests = 0, lastUnderruns = 0, lastRefused = 0;
  M7CountersV1 now{}, last{};
  Rtt rtts[64] = {};
  Output outputs[64] = {};
  uint32_t drawnFrames[64] = {};
  std::deque<uint32_t> undecided; // decoded, and not yet known to be shown or dropped
  Shot shots[64];
  uint64_t submittedUs = 0, intervalUs = 0;
  uint32_t rtp = 0, rtpInterval = 0;
  bool haveRtp = false;
  uint64_t refreshUs = 0;
  uint32_t refresh = 0;
  double refreshPeriod = 0;
  VrrTimingOptions scoring = WithoutVrr;
  IncomingFrameTiming smoothness = score();
  PresentationLateness lateness;

  void fresh() {
    for (Span &s : spans) s = Span();
    for (Shot &s : shots) s = Shot();
    for (Rtt &r : rtts) r = {};
    for (Output &o : outputs) o = {};
    for (uint32_t &f : drawnFrames) f = ~0u;
    undecided.clear(); pacingDrops = 0; composed = false; end = nothingYet();
    before = Point(); hostJerk = Span();
    smoothness = score(); lateness = PresentationLateness();
    counted = haveNetwork = haveVrr = estimated = haveRtp = false;
    assembledUs = decodedUs = videoBytes = lastVideoBytes = displayedUs = submittedUs = intervalUs = refreshUs = 0;
    refreshPeriod = 0; rtpInterval = 0; reanchors = 0;
  }
  IncomingFrameTiming score() const { return IncomingFrameTiming(uint64_t(scoring.toleranceUs), uint64_t(scoring.historySeconds)); }
  CaptureEnd nothingYet() const { return fixed ? CaptureEnd::Waiting : CaptureEnd::Present; }
  static uint64_t since(uint64_t a, uint64_t b) { return a > b ? a - b : 0; }
  void assembled(uint64_t at) {
    if (at && assembledUs && at > assembledUs) spans[IncomingFrametime].add((at - assembledUs) / 1000.0);
    if (at) assembledUs = at;
  }
  Shot &shot(uint64_t id) {
    Shot &s = shots[id % 64];
    if (s.id != id) { s = Shot(); s.id = id; }
    return s;
  }
  // The picture was handed to Windows. Both Tsuki and the pacing plugin say so.
  void presented(Shot &s, uint64_t at) {
    if (s.submittedUs || !at) return;
    s.submittedUs = at;
    if (submittedUs && at > submittedUs) {
      const uint64_t interval = at - submittedUs;
      if (interval < 1000000) spans[RenderingFrametime].add(interval / 1000.0);
      // The change from one interval to the next. A pause breaks the chain.
      if (interval <= 50000 && intervalUs) spans[PresentedSmoothness].add(std::fabs(double(interval) - double(intervalUs)) / 1000);
      intervalUs = interval <= 50000 ? interval : 0;
    }
    submittedUs = at;
    if (!s.real) return;
    spans[Lateness].add(lateness.observe(s.rtp, at) / 1000.0);
    const uint32_t ticks = s.rtp - rtp;
    if (haveRtp && ticks && ticks < 4500) { // up to 50 ms, at 90 kHz
      if (rtpInterval) hostJerk.add(std::fabs(double(ticks) - double(rtpInterval)) / 90);
      rtpInterval = ticks;
    } else rtpInterval = 0;
    rtp = s.rtp; haveRtp = true;
  }
  // The pacing plugin's account of a picture
  void handed(const TimestampFrame &f) {
    Shot &s = shot(f.id);
    s.drawingUs = f.drawing_us; s.haveDrawing = true;
    presented(s, f.submitted_us);
    if (!(f.flags & TS_PACED)) return;
    spans[PacingBuffer].add(f.lateness_us / 1000.0); gauge[PacingBuffer] = f.buffer_us / 1000.0f;
    spans[SmoothingShift].add(f.correction_us / 1000.0);
    if (f.flags & TS_REANCHORED) ++reanchors;
    if (f.flags & TS_VBLANK) { spans[VblankWait].add(f.vblank_wait_us / 1000.0); gauge[VblankWait] = f.trim_us / 1000.0f; }
    if (f.flags & TS_PLANNED) spans[ScheduleError].add(f.error_us / 1000.0);
    spans[ReleaseToPresent].add(f.drawing_us / 1000.0); gauge[ReleaseToPresent] = f.lead_us / 1000.0f;
  }
  void displayed(uint64_t id, uint64_t at, CaptureEnd how) {
    Shot &s = shots[id % 64];
    if (s.id == id && arrived(s, at, how)) displayedUs = at;
  }
  bool arrived(Shot &s, uint64_t at, CaptureEnd how) {
    if (s.shown || !s.capturedUs || at <= s.capturedUs || at - s.capturedUs > 2000000) return false;
    s.shown = true;
    estimated = !s.measured; end = how;
    spans[CaptureToDisplay].add((at - s.capturedUs) / 1000.0);
    return true;
  }
  // By now everything is known about pictures from a moment ago.
  void settle() {
    for (Shot &s : shots) {
      if (!s.id || s.timed || !s.submittedUs || drawnId - s.id > 62 || drawnId - s.id < 2) continue;
      s.timed = true;
      if (s.haveCall || s.haveDrawing) spans[RenderingTime].add((s.callUs + s.drawingUs) / 1000.0);
      if (s.real) queued(s);
      // Windows doesn't say when every kind of picture was shown.
      if (displayedUs && s.submittedUs < displayedUs + DisplayFreshUs) continue;
      if (fixed) end = CaptureEnd::Waiting; else arrived(s, s.submittedUs, CaptureEnd::Submit);
    }
  }
  // How long a frame waited after decoding. The pacing plugin knows when Tsuki
  // began to draw it. Without that plugin, the copy to the graphics card counts too.
  void queued(const Shot &s) {
    const Output &o = outputs[s.frame % 64];
    const uint64_t until = composed ? s.submittedUs : s.drawnUs;
    if (s.haveQueue) spans[FrameQueue].add(s.queueUs / 1000.0);
    else if (o.us && o.frame == s.frame && until >= o.us && until - o.us < 1000000) spans[FrameQueue].add((until - o.us) / 1000.0);
  }
  void listen() {
    if (!audio.stats || audio.stats->version != AudioStats::Version) return;
    const AudioStats &a = *audio.stats;
    const uint32_t count = a.count.load(std::memory_order_acquire), fresh = std::min(count - requests, 200u);
    for (uint32_t i = fresh; i; --i) {
      const AudioStats::Request r = a.recent[(count - i) % 256];
      if (r.interval_ms > 0) spans[AudioDevice].add(r.interval_ms);
      request.add(r.request_ms); spans[AudioBuffer].add(r.buffered_ms);
    }
    requests = count;
    const uint32_t u = a.underruns, f = a.refused;
    underruns += u - lastUnderruns; refusals += f - lastRefused;
    lastUnderruns = u; lastRefused = f;
  }
};
