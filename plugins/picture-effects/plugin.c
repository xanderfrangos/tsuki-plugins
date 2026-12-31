// Sharper upscaling, debanding and dithering that also work in Tsuki's sandbox.
// This draws nothing. It tells Tsuki what to do while it scales the picture, so it
// needs no graphics card. Tsuki calls that an effect plan (sdk/client/include/draw_provider.h).
#include <stdlib.h>
#include <string.h>
#include "draw_provider.h"

static int pick(const char *value, const char *const *names, const uint32_t *amounts, uint32_t *out) {
  for (; value && *names; ++names, ++amounts) if (!strcmp(value, *names)) { *out = *amounts; return 1; }
  return 0;
}
static int apply(StreamingEffectPlanV1 *plan, const char *key, const char *value) {
  // The most a color may differ from those around it to be blended with them, of 255
  static const char *const banding[] = {"Off", "Light", "Medium", "Strong", NULL};
  static const uint32_t thresholds[] = {0, 2, 4, 8};
  // In steps of the screen's color depth
  static const char *const dither[] = {"Off", "Light", "Normal", NULL};
  static const uint32_t steps[] = {0, 1, 2};
  static const char *const onOff[] = {"false", "true", NULL};
  static const uint32_t scale[] = {STREAMING_SCALE_LINEAR, STREAMING_SCALE_SHARP_BILINEAR};
  if (!strcmp(key, "sharp")) return pick(value, onOff, scale, &plan->scale);
  if (!strcmp(key, "debanding")) return pick(value, banding, thresholds, &plan->deband);
  if (!strcmp(key, "dithering")) return pick(value, dither, steps, &plan->dither);
  return 0;
}

static void *begin(const StreamingOpenV1 *info) {
  if (!info || info->size < sizeof(StreamingDrawOpenV1) || ((const StreamingDrawOpenV1 *)info)->backend != STREAMING_DRAW_PLANNING) return NULL;
  StreamingEffectPlanV1 *plan = calloc(1, sizeof *plan);
  if (!plan) return NULL;
  plan->size = sizeof *plan;
  // An unknown value changes nothing. That is no reason to go without the rest.
  for (const char *const *key = (const char *const[]){"sharp", "debanding", "dithering", NULL}; *key; ++key) apply(plan, *key, streaming_setting(info->settings, *key));
  return plan;
}
static int32_t propose(void *plan, StreamingEffectPlanV1 *out) {
  if (!out || out->size < sizeof *out) return -1;
  *out = *(const StreamingEffectPlanV1 *)plan;
  return 0;
}

// From the in-stream menu, during a stream
STREAMING_MEDIA_EXPORT int32_t streaming_apply_setting_v1(void *plan, const char *key, const char *value) { return plan && key ? apply(plan, key, value) : 0; }
STREAMING_MEDIA_EXPORT const StreamingMediaV1 *streaming_get_media_v1(void) {
  static const StreamingDrawPlanV1 table = {
    .draw.base = {.version = STREAMING_MEDIA_ABI, .size = sizeof table, .id = "core.video-draw.xanderfrangos.picture", .contract = "video-draw/1",
                  .capabilities = STREAMING_DRAW_PLAN, .open = begin, .close = free},
    .plan = propose};
  return &table.draw.base;
}
