/* How the in-stream menu reads and changes the settings of a plugin during a stream.
 * C++ plugins get this from live.h. Without the sandbox, the menu looks for the
 * function tsuki_live_v1 in their libraries. */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct TsukiLiveV1 {
  uint32_t size;
  const char *id; // whose settings page this is
  void *self;
  // Copies the value and returns its length, or -1 without a stream or for an unknown key
  int32_t (*get)(void *self, const char *key, char *out, uint32_t capacity);
  // 1 if the running stream follows it from now on, 2 if only the next stream does, otherwise 0
  int32_t (*set)(void *self, const char *key, const char *value);
} TsukiLiveV1;
typedef const TsukiLiveV1 *(*TsukiGetLiveV1)(void);
#ifdef __cplusplus
}
#endif
