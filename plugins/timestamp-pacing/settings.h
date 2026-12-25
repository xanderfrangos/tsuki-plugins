#pragma once
// The plugin's settings, in the fork's terms
#include "live.h"
#include "settings/timestamppacingoptions.h"

inline TimestampPacingOptions timestampOptions(LiveSettings &live) {
  const TimestampPacingOptions defaults;
  TimestampPacingOptions o;
  o.enabled = true;
  const int smoothing[] = {TimestampPacingOptions::SmoothingOff, TimestampPacingOptions::SmoothingLight, TimestampPacingOptions::SmoothingStandard};
  o.smoothing = decltype(o.smoothing)(smoothing[live.pick("smoothing", {"Off", "Light", "Standard"}, 1)]);
  o.targetPerMille = live.number("target", defaults.targetPerMille);
  o.minBufferMs = live.number("min_buffer_ms", defaults.minBufferMs);
  o.maxBufferMs = live.number("max_buffer_ms", defaults.maxBufferMs);
  o.vsyncMarginUs = live.number("vsync_margin_us", defaults.vsyncMarginUs);
  return o.resolved();
}
