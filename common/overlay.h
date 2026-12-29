#pragma once
// Puts an image from canvas.h on the surface Tsuki lends a drawing plugin.
// Everything here runs on Tsuki's presenter thread.
#include <stdint.h>
#include "draw_provider.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct Overlay Overlay;
Overlay *overlay_open(const StreamingOpenV1 *info); // NULL if Tsuki draws with something else than D3D11, or on Linux OpenGL or Vulkan
void overlay_close(Overlay *);
// Premultiplied BGRA, top row first. Returns 0 on failure.
int overlay_upload(Overlay *, const StreamingDrawFrameV1 *, const uint32_t *pixels, int width, int height);
// Clears the surface, then shows the image at this window position, unscaled.
void overlay_draw(Overlay *, const StreamingDrawFrameV1 *, int x, int y);
// The same over an even layer of black, from 0 to 1, that covers the window. It
// replaces what is under the image, so that has to have the black in it already.
void overlay_draw_over(Overlay *, const StreamingDrawFrameV1 *, int x, int y, float black);
#ifdef __cplusplus
}
#endif
