// Sharper upscaling, debanding and dithering that also work in Tsuki's sandbox.
// This draws nothing. It tells Tsuki what to do while it scales the picture, so it
// needs no graphics card. Tsuki calls that an effect plan (sdk/client/include/draw_provider.h).
#include <stdatomic.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "draw_provider.h"
#include "live_table.h"

static const struct Setting {
  const char *key;
  size_t at; // in the plan
  const char *names[5];
  uint32_t amounts[4];
} Settings[] = {
  {"sharp", offsetof(StreamingEffectPlanV1, scale), {"false", "true"}, {STREAMING_SCALE_LINEAR, STREAMING_SCALE_SHARP_BILINEAR}},
  // The most a color may differ from those around it to be blended with them, of 255
  {"debanding", offsetof(StreamingEffectPlanV1, deband), {"Off", "Light", "Medium", "Strong"}, {0, 2, 4, 8}},
  // In steps of the screen's color depth
  {"dithering", offsetof(StreamingEffectPlanV1, dither), {"Off", "Light", "Normal"}, {0, 1, 2}}};
enum { COUNT = sizeof Settings / sizeof *Settings };

static int find(const char *key) { for (int s = 0; s < COUNT; ++s) if (!strcmp(key, Settings[s].key)) return s; return -1; }
static int pick(int s, const char *value) { for (int i = 0; value && Settings[s].names[i]; ++i) if (!strcmp(value, Settings[s].names[i])) return i; return -1; }
static int apply(StreamingEffectPlanV1 *plan, const char *key, const char *value) {
  const int s = find(key), i = s < 0 ? -1 : pick(s, value);
  if (i >= 0) *(uint32_t *)((char *)plan + Settings[s].at) = Settings[s].amounts[i];
  return i >= 0;
}

// For the in-stream menu without the sandbox: which value is saved, counted from 1. Tsuki
// only looks at the plan again when it changes a setting itself, so those count from the next stream on.
static _Atomic int saved[COUNT];
static int32_t get_saved(void *self, const char *key, char *out, uint32_t capacity) {
  const int s = find(key), i = s < 0 ? 0 : saved[s];
  (void)self;
  if (!i || strlen(Settings[s].names[i - 1]) >= capacity) return -1;
  return (int32_t)strlen(strcpy(out, Settings[s].names[i - 1]));
}
static int32_t set_saved(void *self, const char *key, const char *value) {
  const int s = find(key), i = s < 0 ? -1 : pick(s, value);
  (void)self;
  if (i < 0 || !saved[s]) return 0;
  saved[s] = i + 1;
  return 2;
}
STREAMING_MEDIA_EXPORT const TsukiLiveV1 *tsuki_live_v1(void) {
  static const TsukiLiveV1 table = {sizeof table, "core.video-draw.xanderfrangos.picture", NULL, get_saved, set_saved};
  return &table;
}

static void *begin(const StreamingOpenV1 *info) {
  if (!info || info->size < sizeof(StreamingDrawOpenV1) || ((const StreamingDrawOpenV1 *)info)->backend != STREAMING_DRAW_PLANNING) return NULL;
  StreamingEffectPlanV1 *plan = calloc(1, sizeof *plan);
  if (!plan) return NULL;
  plan->size = sizeof *plan;
  // An unknown value changes nothing. That is no reason to go without the rest.
  for (int s = 0; s < COUNT; ++s) {
    const char *value = streaming_setting(info->settings, Settings[s].key);
    apply(plan, Settings[s].key, value);
    saved[s] = pick(s, value) + 1;
  }
  return plan;
}
static void end(void *plan) {
  for (int s = 0; s < COUNT; ++s) saved[s] = 0;
  free(plan);
}
static int32_t propose(void *plan, StreamingEffectPlanV1 *out) {
  if (!out || out->size < sizeof *out) return -1;
  *out = *(const StreamingEffectPlanV1 *)plan;
  return 0;
}

// From the in-stream menu through Tsuki, during a stream in the sandbox
STREAMING_MEDIA_EXPORT int32_t streaming_apply_setting_v1(void *plan, const char *key, const char *value) { return plan && key ? apply(plan, key, value) : 0; }
STREAMING_MEDIA_EXPORT const StreamingMediaV1 *streaming_get_media_v1(void) {
  static const StreamingDrawPlanV1 table = {
    .draw.base = {.version = STREAMING_MEDIA_ABI, .size = sizeof table, .id = "core.video-draw.xanderfrangos.picture", .contract = "video-draw/1",
                  .capabilities = STREAMING_DRAW_PLAN, .open = begin, .close = end},
    .plan = propose};
  return &table.draw.base;
}
