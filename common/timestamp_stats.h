#pragma once
// What the Timestamp Pacing plugin tells the others. It exports
// tsuki_timestamp_stats_v2, and is filled in and read on the presenter thread.
// Tsuki's pacing goes through that plugin even when it only passes it on.
#include <stdint.h>
#include "capture_clock.h"

enum { TS_PACED = 1, TS_REANCHORED = 2, TS_VBLANK = 4, TS_PLANNED = 8, TS_JERK = 16 };
typedef struct { // one frame that was handed to Windows
  uint64_t id, submitted_us;
  uint32_t rtp, drawing_us, flags;
  uint32_t lateness_us, buffer_us; // with TS_PACED, like the rest
  int32_t correction_us;           // how far smoothing moved it
  uint32_t host_jerk_us;           // with TS_JERK
  int32_t vblank_wait_us, trim_us; // with TS_VBLANK
  int32_t error_us;                // handed over this much late, with TS_PLANNED
  uint32_t lead_us;                // the time set aside for drawing
} TimestampFrame;
typedef struct {
  uint32_t size, open;
  uint32_t active, vsync, vrr;     // active: that plugin times the frames
  uint32_t count;                  // frames so far. The last 64 are in recent[count % 64]
  TimestampFrame recent[64];
  uint32_t quality_ppm, qualities; // the score of Tsuki's VRR pacing, and how many there were
  uint64_t text_us;                // when Tsuki last asked for its stats text, which it only does while they show
  M7CaptureClockReader clock;      // from the host's clock to this one, or null
  uint32_t want_quality;           // set by the reader
  uint32_t possible;               // it could time the frames in this V-Sync and VRR mode
  uint32_t queue_us[64];           // like recent: how long that frame waited after decoding. Older versions of the plugin end before this
} TimestampStats;
typedef TimestampStats *(*TsukiTimestampStatsV2)(void);
