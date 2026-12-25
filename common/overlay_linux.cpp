// overlay.h for Linux, on what draw_linux.h expects from Tsuki
#include <SDL.h>
#include "draw_linux.h"
#include "overlay.h"

struct Overlay {
  SDL_Renderer *renderer; // lent, outlives us
  SDL_Texture *texture;
  int width, height;
};

Overlay *overlay_open(const M7OpenV1 *info) {
  if (!lentRenderer(info)) return nullptr;
  return new Overlay{static_cast<SDL_Renderer *>(reinterpret_cast<const M7DrawOpenV1 *>(info)->device), nullptr, 0, 0};
}
void overlay_close(Overlay *o) {
  if (o && o->texture) SDL_DestroyTexture(o->texture);
  delete o;
}
int overlay_upload(Overlay *o, const M7DrawFrameV1 *, const uint32_t *pixels, int width, int height) {
  if (width != o->width || height != o->height || !o->texture) {
    if (o->texture) SDL_DestroyTexture(o->texture);
    o->texture = SDL_CreateTexture(o->renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width, height);
    if (!o->texture) return 0;
    SDL_SetTextureBlendMode(o->texture, SDL_BLENDMODE_NONE); // the surface is empty below it
    o->width = width; o->height = height;
  }
  return !SDL_UpdateTexture(o->texture, nullptr, pixels, width * 4);
}
void overlay_draw(Overlay *o, const M7DrawFrameV1 *frame, int x, int y) { overlay_draw_over(o, frame, x, y, 0); }
void overlay_draw_over(Overlay *o, const M7DrawFrameV1 *, int x, int y, float black) {
  SDL_SetRenderDrawColor(o->renderer, 0, 0, 0, Uint8(black * 255 + 0.5f));
  SDL_RenderClear(o->renderer);
  const SDL_Rect at{x, y, o->width, o->height};
  if (o->texture) SDL_RenderCopy(o->renderer, o->texture, nullptr, &at);
}
