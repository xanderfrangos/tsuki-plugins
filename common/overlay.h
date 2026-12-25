#pragma once
// Puts an image from canvas.h on the surface Tsuki lends a drawing plugin.
// Everything here runs on Tsuki's presenter thread.
#include <stdint.h>
#include "draw_provider.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct Overlay Overlay;
Overlay *overlay_open(const M7OpenV1 *info); // NULL if Tsuki isn't drawing with D3D11
void overlay_close(Overlay *);
// Premultiplied BGRA, top row first. Returns 0 on failure.
int overlay_upload(Overlay *, const M7DrawFrameV1 *, const uint32_t *pixels, int width, int height);
// Clears the surface, then shows the image at this window position, unscaled.
void overlay_draw(Overlay *, const M7DrawFrameV1 *, int x, int y);
#ifdef __cplusplus
}
#endif
