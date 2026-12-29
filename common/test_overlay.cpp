// Pixels through overlay.h and back, on each kind of screen that Tsuki has on Linux
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include "overlay.h"
#include "test_screen.h"

static void pixels() { // the screen's end is part of the test
  TestScreen screen(320, 200);
  check(screen.ready(), "there is a screen");
  StreamingDrawOpenV1 info{};
  screen.lend(info);
  const uint32_t backend = info.backend;
  for (uint32_t other : {0u, uint32_t(STREAMING_DRAW_D3D11), uint32_t(STREAMING_DRAW_GLES), uint32_t(STREAMING_DRAW_GL21), 99u}) { info.backend = other; check(!overlay_open(&info.base), "refuses a graphics API it doesn't know"); }
  info.backend = backend; info.base.size = sizeof(StreamingOpenV1);
  check(!overlay_open(&info.base), "and a Tsuki that doesn't say which");
  info.base.size = sizeof(info);
  Overlay *overlay = overlay_open(&info.base);
  check(overlay, "opens");
  if (!overlay) return;
  // Inside, over each edge, larger than the window, and next to it. Sizes grow and shrink.
  const struct { int x, y, w, h; float black; } places[] = {{10, 20, 64, 48, 0}, {-30, -10, 101, 77, 0.5f}, {300, 190, 50, 50, 0}, {-40, -30, 400, 260, 0.25f},
    {0, 0, 320, 200, 0}, {400, 0, 10, 10, 1}, {5, -60, 33, 59, 0}, {7, 9, 1, 1, 0}};
  for (int round = 0; round < 3; ++round) for (const auto &p : places) {
    std::vector<uint32_t> pixels(size_t(p.w) * p.h);
    for (size_t i = 0; i < pixels.size(); ++i) pixels[i] = uint32_t(i * 2654435761u + uint32_t(round)); // every byte differs, so nothing can be swapped unseen
    StreamingDrawFrameV1 frame{};
    screen.lend(frame);
    check(overlay_upload(overlay, &frame, pixels.data(), p.w, p.h), "uploads");
    if (p.black > 0) overlay_draw_over(overlay, &frame, p.x, p.y, p.black); else overlay_draw(overlay, &frame, p.x, p.y);
    if (round == 1) continue; // three in a row without waiting for any
    const std::vector<uint32_t> shown = screen.read();
    int wrong = 0;
    for (int y = 0; y < 200; ++y) for (int x = 0; x < 320; ++x) {
      const int ix = x - p.x, iy = y - p.y;
      const bool in = ix >= 0 && iy >= 0 && ix < p.w && iy < p.h;
      const uint32_t is = shown[size_t(y) * 320 + x];
      if (in) wrong += is != pixels[size_t(iy) * p.w + ix];
      else wrong += (is & 0xffffff) || std::abs(int(is >> 24) - int(p.black * 255 + 0.5f)) > 1;
    }
    check(!wrong, "every pixel is where it belongs");
  }
  screen.finish();
  overlay_close(overlay);
}

int main() {
  pixels();
  return finish("overlay");
}
