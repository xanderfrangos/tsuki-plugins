#pragma once
// In Tsuki's sandbox no plugin can look into another. There Tsuki passes on what
// the graphs want to know, and what the in-stream menu wants changed.
#include <algorithm>
#include <cstdlib>
#include "live.h"
#include "pacing_provider.h"
#include "timestamp_stats.h"

static_assert(TS_PACED << 4 == STREAMING_DETAIL_PACED && TS_JERK << 4 == STREAMING_DETAIL_JERK, "Tsuki's flags are ours, moved");

// The frame that was handed over last. Tsuki leaves out one with a time over 10 seconds.
inline int32_t lastFrame(const TimestampStats &from, StreamingPacingDetailV1 *out) {
  if (!from.open || !from.count) return 0;
  const uint32_t at = (from.count - 1) % 64;
  const TimestampFrame &f = from.recent[at];
  const auto most = [](uint32_t us) { return std::min(us, 1000000u); };
  const auto within = [](int32_t us) { return std::clamp(us, -1000000, 1000000); };
  StreamingPacingDetailV1 d{};
  d.id = f.id; d.submitted_us = f.submitted_us; d.rtp = f.rtp;
  d.flags = f.flags << 4 | STREAMING_DETAIL_QUEUE | (from.active ? STREAMING_DETAIL_ACTIVE : 0) | (from.vsync ? STREAMING_DETAIL_VSYNC : 0) |
            (from.vrr ? STREAMING_DETAIL_VRR : 0) | (from.possible ? STREAMING_DETAIL_POSSIBLE : 0);
  d.queue_us = most(from.queue_us[at]); d.drawing_us = most(f.drawing_us); d.buffer_us = most(f.buffer_us);
  d.lateness_us = most(f.lateness_us); d.lead_us = most(f.lead_us); d.host_jerk_us = most(f.host_jerk_us);
  d.correction_us = within(f.correction_us); d.vblank_wait_us = within(f.vblank_wait_us); d.trim_us = within(f.trim_us);
  d.error_us = f.flags & TS_PLANNED ? within(f.error_us) : 0;
  *out = d;
  return 1;
}
inline int32_t applySetting(LiveSettings &live, const char *key, const char *value) { return key && value ? live.table.set(live.table.self, key, value) : 0; }
