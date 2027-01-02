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
#include "json.h"
#include "pacing_provider.h"
#include "timestamp_stats.h"
#include "settings/vrrtimingoptions.h"
#include "streaming/video/incomingframetiming.h"

enum GraphId {
  IncomingFrametime, Bandwidth, NetworkLatency, NetworkJitter, NetworkDrops, RenderingFrametime, HostLatency, Reassembly,
  QueueDepth, ClientDrops, DecodingTime, RenderingTime, IncomingSmoothness, AudioBuffer, AudioTrouble, PresentedSmoothness,
  CaptureToDisplay, FrameQueue, GRAPH_COUNT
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

  void arrival(const StreamingArrivalV1 &a) {
    hold h(lock);
    assembled(a.assembled_us);
    videoBytes += a.bytes;
    gauge[NetworkLatency] = float(a.rtt_ms); gauge[NetworkJitter] = float(a.variance_ms); haveNetwork = true;
    if (a.first_us && a.assembled_us >= a.first_us) spans[Reassembly].add((a.assembled_us - a.first_us) / 1000.0);
    smoothness.observe(a.frame, a.rtp);
    rtts[a.frame % 64] = {a.frame, a.rtt_ms};
  }
  void decode(const StreamingDecodedV1 &d) {
    hold h(lock);
    if (!d.output_us) return;
    if (d.submitted_us && d.output_us >= d.submitted_us) spans[DecodingTime].add((d.output_us - d.submitted_us) / 1000.0);
    outputs[d.frame % 64] = {d.frame, d.output_us};
    undecided.push_back(d.frame);
    if (undecided.size() > 64) undecided.pop_front();
  }
  void counters(const StreamingCountersV1 &c) {
    hold h(lock);
    if (!counted) last = c;
    now = c; counted = true;
  }
  // Tsuki passes on how often the sound was interrupted. Only used where the Audio
  // Buffer can't say more, as in the sandbox before the user allows it.
  void sound(const StreamingAudioClockV1 &c) {
    hold h(lock);
    if (!c.rate) return;
    if (haveSound && c.discontinuity > lastBreaks) breaks += c.discontinuity - lastBreaks; // it starts over with a new device
    lastBreaks = c.discontinuity; haveSound = true;
  }
  void gap() { hold h(lock); assembledUs = 0; } // some reports are missing
  // What our other plugins measured, when Tsuki passes it on in its sandbox. It comes
  // a moment later than what they tell us themselves.
  struct Told { bool known = false, vsync = false, vrr = false, timestamp = false; };
  Told told() { hold h(lock); return said; }
  void tell(const Json &reply) {
    hold h(lock);
    if (const Json &profile = reply["profile"]; profile && !said.known) said = {true, profile["vsync"].on(), profile["vrr"].on(), false};
    for (const auto &one : reply["pacing"].members) {
      const Json &from = one.second;
      const uint32_t flags = uint32_t(from["flags"].whole());
      TimestampFrame f{};
      f.id = from["id"].whole(); f.submitted_us = from["submitted_us"].whole(); f.drawing_us = uint32_t(from["drawing_us"].whole());
      late = true;
      if (drawnId != ~0ull && f.id <= drawnId && drawnId - f.id < 60) { // or its place belongs to another picture by now
        Shot &s = shot(f.id);
        // Tsuki said at once when the picture was handed over, if it says so at all
        if (haveCalls) { s.drawingUs = f.drawing_us; s.haveDrawing = true; } else handed(f);
        if (flags & STREAMING_DETAIL_QUEUE) { s.queueUs = uint32_t(from["queue_us"].whole()); s.haveQueue = true; }
      }
      said = {true, (flags & STREAMING_DETAIL_VSYNC) != 0, (flags & STREAMING_DETAIL_VRR) != 0, (flags & STREAMING_DETAIL_ACTIVE) != 0};
    }
    for (const auto &one : reply["audio"].members) {
      const Json &from = one.second;
      const uint32_t u = uint32_t(from["underruns"].whole()), f = uint32_t(from["refused"].whole());
      spans[AudioBuffer].add(double(from["buffered_us"].whole()) / 1000);
      targetMs = float(from["target_us"].whole()) / 1000;
      if (haveBuffer) { underruns += u > lastUnderruns ? u - lastUnderruns : 0; refusals += f > lastRefused ? f - lastRefused : 0; } // a new device starts over
      lastUnderruns = u; lastRefused = f; haveBuffer = true;
    }
  }
  void presentation(const StreamingPresentationV1 &p) {
    hold h(lock);
    switch (p.kind) {
      case STREAMING_SUBMISSION:
        // Decoded frames that a newer one replaced, or that weren't accepted.
        // One that was drawn had a report, which got lost.
        for (; !undecided.empty() && int32_t(undecided.front() - p.frame) < 0; undecided.pop_front())
          pacingDrops += drawnFrames[undecided.front() % 64] != undecided.front();
        if (!undecided.empty() && undecided.front() == p.frame) undecided.pop_front();
        pacingDrops += !p.accepted;
        break;
      case STREAMING_PRESENT_CALL: {
        Shot &s = shot(p.id);
        haveCalls = true;
        if (p.observed_us >= p.time_us) { s.callUs = uint32_t(std::min<uint64_t>(p.observed_us - p.time_us, 1000000)); s.haveCall = true; }
        presented(s, p.time_us);
        break;
      }
      case STREAMING_DISPLAY: composed = true; displayed(p.id, p.time_us, CaptureEnd::Render); break;
      case STREAMING_REFRESH: { // a time, which refresh it belongs to, and which one showed the picture
        composed = false;
        const uint32_t passed = p.sync_refresh - refresh;
        if (refreshUs && p.time_us > refreshUs && passed && passed < 1000) refreshPeriod = double(p.time_us - refreshUs) / passed;
        const int32_t behind = int32_t(p.sync_refresh - p.present_refresh);
        if (refreshPeriod > 0 || !behind) displayed(p.id, uint64_t(double(p.time_us) - behind * refreshPeriod), CaptureEnd::Present);
        refresh = p.sync_refresh; refreshUs = p.time_us;
        break;
      }
      case STREAMING_DISJOINT: refreshUs = 0; refreshPeriod = 0; break;
    }
  }

  // From the presenter, once per picture. pacing may be null.
  void drawing(uint64_t id, const StreamingFrameMeta &m, uint64_t nowUs, TimestampStats *pacing) {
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
    }
    if (id == drawnId) return; // the same picture again
    drawnId = id;
    settle(nowUs);
    Shot &s = shot(id);
    s.drawnUs = nowUs;
    if (streaming_generated(&m)) return;
    s.rtp = m.tags[1]; s.frame = m.tags[0]; s.real = true;
    drawnFrames[s.frame % 64] = s.frame;
    if (!streaming && m.tags[0] != shownFrame) { shownFrame = m.tags[0]; assembled(m.reassembled_us); } // Tsuki's demo clip has no session
    StreamingCaptureClock clock;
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
    for (int id : {IncomingFrametime, RenderingFrametime, HostLatency, Reassembly, DecodingTime, RenderingTime, CaptureToDisplay, PresentedSmoothness, AudioBuffer, FrameQueue}) {
      const Span &s = spans[id];
      Value &v = p.main[id];
      if (s.count) v = {float(s.sum / s.count), s.low, s.high, true};
      else {
        // Without a frame the time so far is the least the next one can take,
        // which shows as a spike. The rest keep their last value.
        v = before.main[id];
        const bool interval = id == IncomingFrametime || id == RenderingFrametime;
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
    p.second[PresentedSmoothness] = hostJerk.count ? float(hostJerk.sum / hostJerk.count) : before.second[PresentedSmoothness];
    p.estimated = estimated; p.end = end;
    if (end == CaptureEnd::Waiting) p.main[CaptureToDisplay].has = false;
    if (audio.stats || haveBuffer) {
      one(AudioTrouble, float(underruns + refusals), true);
      p.second[AudioTrouble] = float(underruns); p.second[AudioBuffer] = audio.stats ? float(audio.stats->target_ms) : targetMs;
    } else if (haveSound) {
      one(AudioTrouble, float(breaks), true);
      p.second[AudioTrouble] = -1; // not known
    }
    breaks = 0;
    hostJerk = Span(); underruns = refusals = pacingDrops = 0;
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
  Told said;
  bool late = false, haveBuffer = false, haveCalls = false;
  bool listened = false, leftover = false; // to the shared sound numbers, and before this stream
  float targetMs = 0;
  bool streaming = false, counted = false, haveNetwork = false, haveSound = false, estimated = false, fixed = false, composed = false;
  CaptureEnd end = CaptureEnd::Present;
  Span spans[GRAPH_COUNT], hostJerk;
  float gauge[GRAPH_COUNT] = {};
  Point before;
  uint64_t assembledUs = 0, videoBytes = 0, lastVideoBytes = 0, drawnId = ~0ull, displayedUs = 0;
  uint32_t shownFrame = 0, paced = 0, underruns = 0, refusals = 0, pacingDrops = 0;
  uint32_t requests = 0, lastUnderruns = 0, lastRefused = 0, breaks = 0, lastBreaks = 0;
  StreamingCountersV1 now{}, last{};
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

  void fresh() {
    for (Span &s : spans) s = Span();
    for (Shot &s : shots) s = Shot();
    for (Rtt &r : rtts) r = {};
    for (Output &o : outputs) o = {};
    for (uint32_t &f : drawnFrames) f = ~0u;
    undecided.clear(); pacingDrops = 0; composed = false; end = nothingYet();
    before = Point(); hostJerk = Span();
    smoothness = score();
    said = {}; late = haveBuffer = haveCalls = false;
    leftover = listened; underruns = refusals = 0; targetMs = 0;
    breaks = 0; counted = haveNetwork = haveSound = estimated = haveRtp = false;
    assembledUs = videoBytes = lastVideoBytes = displayedUs = submittedUs = intervalUs = refreshUs = 0;
    refreshPeriod = 0; rtpInterval = 0;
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
  void settle(uint64_t nowUs) {
    for (Shot &s : shots) {
      if (late && nowUs < s.submittedUs + 150000 && drawnId - s.id < 50) continue; // the pacing plugin's part may still come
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
  // How far a counter got since the last look. It starts over when the sound does
  static uint32_t more(uint32_t now, uint32_t &last) { const uint32_t n = now >= last ? now - last : now; last = now; return n; }
  void listen() {
    if (!audio.stats || audio.stats->version != AudioStats::Version) return;
    const AudioStats &a = *audio.stats;
    const uint32_t count = a.count.load(std::memory_order_acquire), u = a.underruns, f = a.refused;
    if (leftover && u >= lastUnderruns && f >= lastRefused) { lastUnderruns = u; lastRefused = f; } // still the numbers of the stream before
    if (leftover || count < requests) requests = leftover ? count : 0;
    leftover = false; listened = true;
    const uint32_t fresh = std::min(count - requests, 200u);
    for (uint32_t i = fresh; i; --i) {
      const AudioStats::Request r = a.recent[(count - i) % 256];
      spans[AudioBuffer].add(r.buffered_ms);
    }
    requests = count;
    underruns += more(u, lastUnderruns); refusals += more(f, lastRefused);
  }
};
