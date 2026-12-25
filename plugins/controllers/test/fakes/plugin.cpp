// Stands in for the scaler or Timestamp Pacing, with settings the menu can change
#include <windows.h>
#include "live.h"
#include "timestamp_stats.h"
static LiveSettings live{ID};
TSUKI_LIVE(live)
static uint32_t state;
static TimestampStats stats;
#define EXPORT extern "C" __declspec(dllexport)
EXPORT void fake_load(const M7SettingV1 *settings) { settings ? live.load(settings) : live.stop(); }
EXPORT void fake_state(uint32_t s) { state = stats.possible = s; }
#ifdef SCALER
EXPORT uint32_t tsuki_scaler_state_v1() { return state; }
#else
EXPORT TimestampStats *tsuki_timestamp_stats_v2() { return &stats; }
#endif
