#pragma once
#include <stdint.h>
// Shared by the Timestamp Pacing and graphs plugins. Timestamp Pacing exports
// tsuki_timestamp_stats_v1, which returns the numbers for its latest frame.
typedef struct {
  uint32_t active, frames; // frames counts up, so a reader can tell a new one
  uint32_t period_us, buffer_us, lateness_us;
  int32_t correction_us; // how far smoothing moved the frame
  uint32_t paced;
} TimestampStats;
