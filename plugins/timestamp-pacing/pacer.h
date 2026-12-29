#pragma once
// When to show each frame, by the fork's timing rules in fork/. Shared by the
// Windows plugin (plugin.cpp) and the Linux one (linux.cpp), which connect it to
// Tsuki. Everything runs on Tsuki's presenter thread.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include "frame_timing.h"
#include "streaming/video/ffmpeg-renderers/pacer/timestamppacingpolicy.h"
#include "timestamp_stats.h"

struct Pacer {
  static constexpr uint64_t MarginStepUs = 250, SmallestMarginUs = 1000;
  const TimestampPacingOptions &chosen;
  const bool vsync;
  double refreshUs;
  const int fps;
  uint64_t maximumHoldUs; // Tsuki ignores a time further ahead than this
  uint64_t latchUs = 0;   // the display takes its frame this long before a refresh
  bool hurries = false;   // hand over a frame at once when it missed its refresh
  bool replaces = false;  // a second frame for the same refresh takes the first one's place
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
  struct Shown { uint64_t id, vblankUs; } shown[64]{};
  uint64_t plannedVblankUs = 0, plannedUs = 0;
  // G-Sync or FreeSync turned on in the driver keeps the screen in step with the
  // frames even when Tsuki's VRR setting is off. Then there is no fixed grid.
  uint64_t refreshSeenUs = 0;
  uint32_t refreshSeen = 0;
  int stretched = 0;
  bool follows = false;
  bool inTime = false; // it could be handed over its whole margin ahead
  uint32_t frames = 0, late = 0, repeats = 0, missed = 0; // for the log
  TimestampFrame next{}; // on its way to the screen

  Pacer(const TimestampPacingOptions &options, int fps, double refreshUs, bool vsync, uint64_t maximumHoldUs)
      : chosen(options), vsync(vsync), refreshUs(refreshUs), fps(fps), maximumHoldUs(maximumHoldUs) {}
  void reset() {
    timing.configure(chosen, fps);
    refreshSeenUs = 0;
    stretched = 0;
    follows = false;
    startGrid();
  }
  // The refreshes start over, such as on another screen. The host's rhythm stays.
  void startGrid() {
    grid.configure(refreshUs);
    phase.reset();
    lagCount = 0;
    marginUs = limitMargin(chosen.vsyncMarginUs);
    lastVblankUs = 0;
    std::memset(shown, 0, sizeof(shown));
  }

  uint64_t limitMargin(int64_t us) const {
    const int64_t most = int64_t(refreshUs * 0.8);
    return uint64_t(std::clamp<int64_t>(us, std::min<int64_t>(SmallestMarginUs, most), most));
  }

  // ownUs is how long the frame was stuck behind our own wait for the one before.
  // That is not network or decoder delay. Counting it would make the buffer pay
  // for itself.
  uint64_t plan(const StreamingFrameMeta &frame, uint64_t decodedUs, uint64_t nowUs, uint64_t ownUs) {
    plannedVblankUs = 0;
    if (streaming_generated(&frame)) return nowUs;
    uint64_t queuedUs = 0;
    if (frame.reassembled_us && frame.decode_submit_us > frame.reassembled_us) queuedUs = frame.decode_submit_us - frame.reassembled_us;
    ownUs = std::min(ownUs, queuedUs);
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
    const uint64_t targetUs = std::min(d.targetUs, nowUs + maximumHoldUs);
    if (!vsync || follows || !grid.valid(nowUs)) return targetUs;

    const uint64_t ownVblankUs = phase.assign(targetUs, grid);
    phase.update(targetUs, ownVblankUs, grid.periodUs(), timing.sourcePeriodUs());
    // Every frame Tsuki presents is shown, one per refresh. Two frames planned
    // for the same one would only wait in the system's queue instead of here.
    uint64_t vblankUs = ownVblankUs;
    if (!replaces && lastVblankUs && double(vblankUs) < double(lastVblankUs) + grid.periodUs() / 2)
      vblankUs = grid.atOrAfter(double(lastVblankUs) + grid.periodUs() / 2);
    // Too late for that refresh already: it will be shown at a later one.
    vblankUs = std::max(vblankUs, grid.atOrAfter(double(nowUs + drawUs + latchUs)));
    inTime = vblankUs >= nowUs + drawUs + marginUs;
    next.flags |= TS_VBLANK;
    next.vblank_wait_us = int32_t(int64_t(vblankUs) - int64_t(targetUs));
    next.trim_us = int32_t(phase.trimUs());
    plannedVblankUs = vblankUs;
    // It gets the first refresh it can either way. Waiting for that here would
    // only keep the next frame from being decoded, and that one would be late too.
    if (hurries && vblankUs > ownVblankUs) return nowUs;
    return std::min(vblankUs - marginUs, nowUs + maximumHoldUs);
  }

  void drew(uint64_t sampleUs) {
    sampleUs = std::min<uint64_t>(sampleUs, 8000);
    // Quick to follow a slow frame and slow to forget it, as in the fork.
    drawUs = sampleUs > drawUs ? drawUs + (sampleUs - drawUs) / 4 : drawUs - (drawUs - sampleUs) / 100;
    drawUs = std::max<uint64_t>(drawUs, 200);
  }
  void commit(uint64_t id) {
    if (!plannedVblankUs) return;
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
        startGrid();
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
};
