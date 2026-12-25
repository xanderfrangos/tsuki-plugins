#pragma once
// What Tsuki might lend a drawing plugin on Linux. This is a guess: video-draw/1
// only exists on Windows today. Its frame repair plugins get Tsuki's SDL_Renderer
// on Linux, so this expects the same for drawing:
//   M7DrawOpenV1.device     the SDL_Renderer
//   M7DrawFrameV1.context   the SDL_Renderer again, already set to draw on
//   M7DrawFrameV1.target    an SDL_Texture, which is the layer's surface
// Once Tsuki has a real interface, change this file and overlay_linux.cpp, and
// nothing else in the graphs or the menu. Until then only the tests turn the guess
// on. The normal build refuses whatever it is lent, because taking one thing for
// another would crash the stream.
#include "draw_provider.h"
#ifdef TSUKI_DRAW_GUESS
enum : uint32_t { M7_DRAW_SDL = 0x7ffffff0 }; // not a number Tsuki would pick
inline bool lentRenderer(const M7OpenV1 *info) {
  const auto *o = reinterpret_cast<const M7DrawOpenV1 *>(info);
  return info->size >= sizeof(*o) && o->backend == M7_DRAW_SDL && o->device;
}
#else
inline bool lentRenderer(const M7OpenV1 *) { return false; }
#endif
