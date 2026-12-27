#pragma once
// The plugin's settings, in the fork's terms. The rest are the fork's defaults.
#include "live.h"
#include "settings/timestamppacingoptions.h"

inline TimestampPacingOptions timestampOptions(LiveSettings &live) {
  TimestampPacingOptions o;
  o.enabled = true;
  const int smoothing[] = {TimestampPacingOptions::SmoothingOff, TimestampPacingOptions::SmoothingLight, TimestampPacingOptions::SmoothingStandard};
  o.smoothing = decltype(o.smoothing)(smoothing[live.pick("smoothing", {"Off", "Light", "Standard"}, 1)]);
  return o.resolved();
}
