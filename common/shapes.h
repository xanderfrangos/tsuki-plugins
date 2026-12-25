#pragma once
// What canvas.h draws with, the same on both systems
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

using Colour = uint32_t; // 0xAARRGGBB, not premultiplied
inline Colour fade(Colour c, float by) { return (c & 0xffffff) | Colour(std::min(255.0f, (c >> 24) * by + 0.5f)) << 24; }

struct Box {
  float x, y, w, h;
  float right() const { return x + w; }
  float bottom() const { return y + h; }
  float middle() const { return y + h / 2; }
  float centre() const { return x + w / 2; }
  Box grown(float by) const { return {x - by, y - by, w + by * 2, h + by * 2}; }
  Box moved(float dx, float dy) const { return {x + dx, y + dy, w, h}; }
};
struct Spot { float x, y; };
enum class Align { Left, Centre, Right };
struct Type { // display is for titles, in the Gamepad UI's second typeface
  float size;
  int weight = 400;
  float spacing = 0;
  bool display = false;
};
