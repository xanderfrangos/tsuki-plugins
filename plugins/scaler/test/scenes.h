#pragma once
// Test pictures as streams would send them, and measurements of what is shown.
// For C and C++. The file that includes this has the shown picture, from 0 to 1:
//   seen[y * shown_w + x][colour], shown_w, shown_h
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *name; int fmt, ten, full; } Stream;
static const Stream H264 = {"H.264 8-bit 4:2:0", 0x0001, 0, 0}, H264_444 = {"H.264 8-bit 4:4:4", 0x0004, 0, 1},
                    HEVC10 = {"HEVC 10-bit 4:2:0", 0x0200, 1, 0}, HEVC10_444 = {"HEVC 10-bit 4:4:4", 0x0800, 1, 1},
                    PYRO = {"PyroWave 10-bit 4:2:0", 0x40000, 1, 0}, PYRO_444 = {"PyroWave 10-bit 4:4:4", 0x80000, 1, 1};
typedef void (*Scene)(double u, double v, double *rgb); // in picture coordinates from 0 to 1
static Stream s;
static int SW, SH, full_range, hdr;

// Every sample is the scene at that spot, averaged over the area it stands for.
static uint8_t *encode(Scene scene, int grid, size_t *bytes) {
  const int cw = s.full ? SW : (SW + 1) / 2, ch = s.full ? SH : (SH + 1) / 2;
  const size_t luma = (size_t)SW * SH, chroma = (size_t)cw * ch, n = luma + 2 * chroma;
  const double top = s.ten ? 1023 : 255, unit = s.ten ? 4 : 1;
  const double kr = hdr ? .2627 : .2126, kb = hdr ? .0593 : .0722, kg = 1 - kr - kb;
  const double black = full_range ? 0 : 16 * unit, range = full_range ? top : 219 * unit, crange = full_range ? top : 224 * unit;
  *bytes = n * (s.ten ? 2 : 1);
  uint8_t *out = (uint8_t *)malloc(*bytes);
  double (*rgb)[3] = (double (*)[3])malloc(luma * sizeof(*rgb));
  for (int y = 0; y < SH; ++y) for (int x = 0; x < SW; ++x) {
    double sum[3] = {0}, c[3];
    for (int j = 0; j < grid; ++j) for (int i = 0; i < grid; ++i) {
      scene((x + (i + .5) / grid) / SW, (y + (j + .5) / grid) / SH, c);
      for (int k = 0; k < 3; ++k) sum[k] += c[k];
    }
    for (int k = 0; k < 3; ++k) rgb[(size_t)y * SW + x][k] = sum[k] / (grid * grid);
  }
#define PUT(at, value) do { double v_ = fmin(fmax(round(value), 0), top); if (s.ten) ((uint16_t *)out)[at] = (uint16_t)v_; else out[at] = (uint8_t)v_; } while (0)
#define LUMA(c) (kr * (c)[0] + kg * (c)[1] + kb * (c)[2])
  for (size_t i = 0; i < luma; ++i) PUT(i, black + range * LUMA(rgb[i]));
  const int left = !s.full && !(s.fmt & 0xf0000); // H.264, HEVC and AV1 centre chroma on the left column
  for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) {
    double c[3] = {0, 0, 0}, w = 0;
    if (s.full) { memcpy(c, rgb[(size_t)y * SW + x], sizeof(c)); w = 1; }
    else for (int j = 0; j < 2; ++j) for (int i = left ? -1 : 0; i < 2; ++i) {
      const int px = (int)fmin(fmax(2 * x + i, 0), SW - 1), py = (int)fmin(2 * y + j, SH - 1);
      const double k = left && i == 0 ? 2 : 1;
      for (int q = 0; q < 3; ++q) c[q] += k * rgb[(size_t)py * SW + px][q];
      w += k;
    }
    for (int q = 0; q < 3; ++q) c[q] /= w;
    const size_t at = (size_t)y * cw + x;
    PUT(luma + at, 128 * unit + crange * (c[2] - LUMA(c)) / (2 * (1 - kb)));
    PUT(luma + chroma + at, 128 * unit + crange * (c[0] - LUMA(c)) / (2 * (1 - kr)));
  }
  free(rgb);
  return out;
}

static float g(int x, int y) { return seen[(size_t)y * shown_w + x][1]; }
// Average difference from the scene, in steps of 255. Every fifth pixel falls on
// all positions between the stream's pixels. The proof looked at every third one,
// which at 1.5x only ever sees the pixels that are easiest to get right.
static double error_at(Scene scene, int first, int step) {
  double q = 0, c[3]; size_t n = 0;
  for (int y = first; y < (int)shown_h; y += step) for (int x = first; x < (int)shown_w; x += step) {
    double sum[3] = {0};
    for (int j = 0; j < 8; ++j) for (int i = 0; i < 8; ++i) { scene((x + (i + .5) / 8) / shown_w, (y + (j + .5) / 8) / shown_h, c); for (int k = 0; k < 3; ++k) sum[k] += c[k] / 64; }
    for (int k = 0; k < 3; ++k, ++n) q += pow(seen[(size_t)y * shown_w + x][k] - sum[k], 2);
  }
  return sqrt(q / n) * 255;
}
static double error(Scene scene) { return error_at(scene, 2, 5); }
static double error_as_proof(Scene scene) { return error_at(scene, 0, 3); }
static void grey(double *c, double v) { c[0] = c[1] = c[2] = v; }
static void art(double u, double v, double *c) { // rings and thin slanted lines
  const double x = u * 640, y = v * 360, r = hypot(x - 200, y - 180);
  double a = fmod(r, 14) < 5 && r < 150 ? .85 : .15;
  if (x > 380) a = fabs(fmod(x * .94 + y * .34, 17) - 8) < 1.6 ? .9 : .2;
  grey(c, a);
}
static void colours(double u, double v, double *c) { // smooth, so that chroma sharpness does not matter
  c[0] = .5 + .45 * sin(6.3 * u); c[1] = .5 + .45 * sin(6.3 * v + 1); c[2] = .5 + .45 * cos(6.3 * (u + v));
}
static void bars(double u, double v, double *c) { // slanted colour edges show where chroma sits
  static const double set[8][3] = {{.9, .1, .1}, {.1, .1, .9}, {.1, .8, .1}, {.9, .1, .9}, {.9, .9, .1}, {.1, .8, .8}, {.8, .4, .1}, {.2, .2, .2}};
  memcpy(c, set[(int)(u * 33 + v * 5) % 8], sizeof(set[0]));
}
static void flat(double u, double v, double *c) { (void)u; (void)v; grey(c, .5); }
static void black(double u, double v, double *c) { (void)u; (void)v; grey(c, 0); }
static void white(double u, double v, double *c) { (void)u; (void)v; grey(c, 1); }
static void split(double u, double v, double *c) { (void)v; grey(c, u < .5 ? .2 : .8); }
static void stripes(double u, double v, double *c) { (void)v; grey(c, (int)(u * SW) & 1 ? .9 : .1); }
static void ramp(double u, double v, double *c) { (void)v; grey(c, .25 + (int)(u * SW / 48) / 219.); } // one 8-bit step every 48 pixels

static double mean(void) { double a = 0; for (size_t i = 0; i < (size_t)shown_w * shown_h; ++i) a += seen[i][1]; return a / (shown_w * shown_h); }
static void range(float *lo, float *hi) { *lo = 2; *hi = -1; for (size_t i = 0; i < (size_t)shown_w * shown_h; ++i) for (int k = 0; k < 3; ++k) { *lo = fminf(*lo, seen[i][k]); *hi = fmaxf(*hi, seen[i][k]); } }
static double wobble(void) { double a = 0, q = 0; int n = 0; for (int x = 8; x < (int)shown_w - 8; ++x, ++n) { double v = g(x, shown_h / 2); a += v; q += v * v; } a /= n; return sqrt(fmax(q / n - a * a, 0)); }
static int longest_flat(void) { int best = 0, run = 1; for (int x = 81; x + 80 < (int)shown_w; ++x) { run = g(x, shown_h / 2) == g(x - 1, shown_h / 2) ? run + 1 : 1; if (run > best) best = run; } return best; }
static double band_error(void) { // 16x16 averages against the smooth ramp the steps stand for
  double worst = 0;
  for (int x = 80; x + 80 < (int)shown_w; x += 8) {
    double a = 0;
    for (int j = 0; j < 16; ++j) for (int i = 0; i < 16; ++i) a += g(x + i - 8, shown_h / 2 + j - 8);
    worst = fmax(worst, fabs(a / 256 - (.25 + (x / 48. - .5) / 219)) * 219);
  }
  return worst;
}
