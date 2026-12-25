// scaler-test PLUGIN.dll PART
// Runs the scaler plugin in Tsuki's real Windows presenter and measures what is
// shown. Parts: colour up10 up8 up444 down effects hdr life live cost. Prints a line per check and
// exits with 1 if any is out of bounds. The windows are off screen.
#include <math.h>

typedef struct { const char *name; int fmt, ten, full; } Stream;
static const Stream H264 = {"H.264 8-bit 4:2:0", 0x0001, 0, 0}, H264_444 = {"H.264 8-bit 4:4:4", 0x0004, 0, 1},
                    HEVC10 = {"HEVC 10-bit 4:2:0", 0x0200, 1, 0}, HEVC10_444 = {"HEVC 10-bit 4:4:4", 0x0800, 1, 1},
                    PYRO = {"PyroWave 10-bit 4:2:0", 0x40000, 1, 0}, PYRO_444 = {"PyroWave 10-bit 4:4:4", 0x80000, 1, 1};
typedef void (*Scene)(double u, double v, double *rgb); // in picture coordinates from 0 to 1

static const M7MediaV1 *flt;
static const M7DrawMediaV1 *drw;
static void *fc, *dc;
static DrawInputs in;
static Stream s;
static int SW, SH, full_range, hdr, failed;
static uint64_t id;

static void check(int ok, const char *what) { printf("  %s: %s\n", what, ok ? "yes" : "NO  <-- FAILED"); failed |= !ok; }
static void within(double value, double most, const char *what, const char *unit) {
  printf("  %-46s %8.3f %s (at most %g)%s\n", what, value, unit, most, value <= most ? "" : "  <-- FAILED");
  failed |= !(value <= most);
}

static M7FrameMeta tag(uint64_t n) {
  return (M7FrameMeta){.tags = {(uint32_t)n, (uint32_t)n * 1500, 1u | (full_range ? 2u : 0), (uint32_t)hdr}, .reassembled_us = 1, .decode_submit_us = 1};
}
// Every sample is the scene at that spot, averaged over the area it stands for.
static uint8_t *encode(Scene scene, int grid, size_t *bytes) {
  const int cw = s.full ? SW : (SW + 1) / 2, ch = s.full ? SH : (SH + 1) / 2;
  const size_t luma = (size_t)SW * SH, chroma = (size_t)cw * ch, n = luma + 2 * chroma;
  const double top = s.ten ? 1023 : 255, unit = s.ten ? 4 : 1;
  const double kr = hdr ? .2627 : .2126, kb = hdr ? .0593 : .0722, kg = 1 - kr - kb;
  const double black = full_range ? 0 : 16 * unit, range = full_range ? top : 219 * unit, crange = full_range ? top : 224 * unit;
  *bytes = n * (s.ten ? 2 : 1);
  uint8_t *out = malloc(*bytes);
  double (*rgb)[3] = malloc(luma * sizeof(*rgb));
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
    double c[3] = {0}, w = 0;
    if (s.full) { memcpy(c, rgb[(size_t)y * SW + x], sizeof(c)); w = 1; }
    else for (int j = 0; j < 2; ++j) for (int i = left ? -1 : 0; i < 2; ++i) {
      const int px = min(max(2 * x + i, 0), SW - 1), py = min(2 * y + j, SH - 1);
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

static void start(Stream stream, int sw, int sh, int ow, int oh, const M7SettingV1 *settings) {
  s = stream; SW = sw; SH = sh;
  window = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"m7-draw-test", L"scaler test", WS_POPUP | WS_VISIBLE, -20000, -20000, ow, oh, NULL, NULL, NULL, NULL);
  assert(window);
  const uint8_t layout[6] = {130, 1, 2, 3, 0, 0};
  view = ml_dxgi_open(NULL, s.fmt, 0, NULL, NULL, sw, sh, 60, 0, 0, 0, layout, NULL, 0);
  assert(view && view->ten == s.ten && view->full == s.full);
  M7DrawOpenV1 o = {.base = {.size = sizeof(o), .settings = settings, .width = sw, .height = sh, .format = s.fmt}, .device = ml_dxgi_device(view), .backend = M7_DRAW_D3D11};
  M7OpenV1 fo = o.base;
  fo.size = sizeof(fo);
  fc = flt->open(&fo); dc = drw->base.open(&o.base);
  assert(fc && dc);
  in = (DrawInputs){.effect = {.context = dc, .id = "core.video-draw.xanderfrangos.scaler", .run = drw->effect}, .view = {{0, 0, 1, 1}, {0, 0, 1, 1}}};
}
static void stop(void) { drw->base.close(dc); flt->close(fc); ml_dxgi_close(view); DestroyWindow(window); }
static void put(uint64_t n, const uint8_t *yuv, DrawInputs *draws) {
  M7FrameMeta m = tag(n);
  TraceSample sample;
  MSG msg;
  while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
  assert(SUCCEEDED(ml_dxgi_submit(view, yuv, n, 0, 0, &m, clock_us(view), &sample, NULL, draws)));
}
static void keep(uint64_t n, uint8_t *yuv, size_t bytes) { M7FrameMeta m = tag(n); assert(flt->filter(fc, yuv, bytes, &m) == 0); }
static void stock(uint8_t *yuv) { put(++id, yuv, NULL); }
static int plugin(uint8_t *yuv, size_t bytes) { keep(++id, yuv, bytes); put(id, yuv, &in); assert(in.ran); return in.effect.result; }
static void resize(int w, int h) { SetWindowPos(window, NULL, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); }

static float g(int x, int y) { return seen[(size_t)y * shown_w + x][1]; }
// Average difference from the scene, in steps of 255. Every fifth pixel falls on
// all positions between the stream's pixels. The proof looked at every third one,
// which at 1.5x only ever sees the pixels that are easiest to get right.
static double error_at(Scene scene, UINT first, UINT step) {
  double q = 0, c[3]; size_t n = 0;
  for (UINT y = first; y < shown_h; y += step) for (UINT x = first; x < shown_w; x += step) {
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
static double wobble(void) { double a = 0, q = 0; int n = 0; for (UINT x = 8; x < shown_w - 8; ++x, ++n) { double v = g(x, shown_h / 2); a += v; q += v * v; } a /= n; return sqrt(fmax(q / n - a * a, 0)); }
static int longest_flat(void) { int best = 0, run = 1; for (UINT x = 81; x + 80 < shown_w; ++x) { run = g(x, shown_h / 2) == g(x - 1, shown_h / 2) ? run + 1 : 1; if (run > best) best = run; } return best; }
static double band_error(void) { // 16x16 averages against the smooth ramp the steps stand for
  double worst = 0;
  for (int x = 80; x + 80 < (int)shown_w; x += 8) {
    double a = 0;
    for (int j = 0; j < 16; ++j) for (int i = 0; i < 16; ++i) a += g(x + i - 8, shown_h / 2 + j - 8);
    worst = fmax(worst, fabs(a / 256 - (.25 + (x / 48. - .5) / 219)) * 219);
  }
  return worst;
}
#define SET(...) (const M7SettingV1[]){__VA_ARGS__, {NULL, NULL}}

// The same size as the window, so only the colour conversion is compared.
static void part_colour(void) {
  const Stream all[] = {H264, H264_444, HEVC10, HEVC10_444, PYRO, PYRO_444};
  for (int i = 0; i < 6; ++i) for (full_range = 0; full_range < 2; ++full_range) {
    size_t n;
    start(all[i], 640, 360, 640, 360, SET({"upscaler", "Off"}, {"dithering", "Fast"}));
    uint8_t *p = encode(colours, 1, &n), *b = encode(bars, 4, &n);
    printf("%s, %s range\n", all[i].name, full_range ? "full" : "limited");
    stock(p); double was = error(colours); assert(plugin(p, n) == 1); double now = error(colours);
    printf("  Tsuki alone %.3f\n", was); within(now, fmax(was + .15, .75), "smooth colours, error", "of 255");
    stock(b); was = error(bars); assert(plugin(b, n) == 1); now = error(bars);
    printf("  Tsuki alone %.3f\n", was); within(now, was + .3, "colour edges, error", "of 255");
    free(p); free(b); stop();
  }
  full_range = 0;
}
static void part_up(int from) {
  static const struct { const char *name; double large, small; } up[] = {{"FSR1", 10.6, 3.2}, {"MAKO", 13.8, 4.5}, {"LS1", 8.9, 3.0}};
  const Stream all[] = {PYRO, H264, HEVC10_444};
  for (int i = from, u = 0; u < 3; ++u) {
    // The proof was measured with these sharpness settings.
    const M7SettingV1 *set = SET({"upscaler", up[u].name}, {"fsr1_sharpness", "90"}, {"mako_sharpness", "50"}, {"ls1_sharpness", "50"});
    size_t n;
    printf("%s, %s\n", up[u].name, all[i].name);
    start(all[i], 640, 360, 1920, 1080, set);
    uint8_t *p = encode(art, 8, &n), *A = encode(split, 1, &n), *B = encode(flat, 1, &n);
    stock(p); printf("  Tsuki alone, 360p to 1080p, over all pixels: %.3f\n", error(art));
    assert(plugin(p, n) == 1); within(error_as_proof(art), up[u].large, "360p to 1080p, error as in the notes", "of 255");
    printf("  360p to 1080p, error over all pixels: %.3f\n", error(art));
    // Two frames decoded before either is drawn
    keep(id + 1, A, n); keep(id + 2, B, n);
    put(++id, A, &in); int ok = g(100, 500) < .3f && g(1800, 500) > .7f;
    put(++id, B, &in); ok &= fabsf(g(100, 500) - .5f) < .01f && fabsf(g(1800, 1000) - .5f) < .01f;
    check(ok, "a frame drawn late is the right one");
    resize(1600, 1200); assert(plugin(A, n) == 1);
    check(shown_w == 1600 && shown_h == 1200 && g(100, 20) == 0 && g(100, 1180) == 0 && fabsf(g(100, 600) - .2f) < .02f && fabsf(g(1500, 600) - .8f) < .02f,
          "a 4:3 window has black bars and the whole picture");
    resize(640, 360); check(plugin(A, n) == 0 && fabsf(g(100, 100) - .2f) < .02f, "left to Tsuki at the stream's own size");
    free(p); free(A); free(B); stop();
    start(all[i], 1280, 720, 1920, 1080, set);
    p = encode(art, 8, &n);
    stock(p); const double was = error(art); printf("  Tsuki alone, 720p to 1080p, over all pixels: %.3f\n", was);
    assert(plugin(p, n) == 1); within(error_as_proof(art), up[u].small, "720p to 1080p, error as in the notes", "of 255");
    within(error(art), was, "720p to 1080p, error over all pixels", "of 255");
    free(p); stop();
  }
}
static void part_up10(void) { part_up(0); }
static void part_up8(void) { part_up(1); }
static void part_up444(void) { part_up(2); }
static void part_down(void) {
  static const struct { const char *name; double most; } filter[] = {{"Bicubic", .01}, {"Mitchell", .06}, {"Lanczos", .004}};
  const Stream all[] = {PYRO, H264};
  for (int i = 0; i < 2; ++i) for (int k = 0; k < 3; ++k) {
    size_t n;
    printf("%s, %s\n", filter[k].name, all[i].name);
    start(all[i], 1280, 720, 900, 506, SET({"downscaler", filter[k].name}));
    uint8_t *p = encode(stripes, 1, &n), *f = encode(colours, 1, &n);
    stock(p); printf("  Tsuki alone %.4f\n", wobble());
    assert(plugin(p, n) == 1); within(wobble(), filter[k].most, "720p to 506p, stripes that become a pattern", "");
    assert(plugin(f, n) == 1); within(error(colours), .8, "smooth colours, error", "of 255");
    resize(700, 700); assert(plugin(f, n) == 1); check(g(10, 10) == 0 && g(10, 690) == 0, "still right after a resize");
    free(p); free(f); stop();
  }
}
static void part_effects(void) {
  const Stream all[] = {PYRO, H264};
  for (int i = 0; i < 2; ++i) {
    size_t n;
    const double top = all[i].ten ? 1023 : 255;
    static const char *level[4] = {"Light", "Medium", "Strong", "Grain only"};
    for (int k = 0; k < 4; ++k) {
      start(all[i], 1280, 720, 1280, 720, SET({"debanding", level[k]}, {"dithering", "Fast"}));
      uint8_t *p = encode(ramp, 1, &n);
      printf("Debanding %s, %s\n", level[k], all[i].name);
      stock(p); printf("  Tsuki alone: %d pixels, off by %.3f\n", longest_flat(), band_error());
      assert(plugin(p, n) == 1); within(longest_flat(), 24, "longest flat band", "pixels");
      if (k == 1 || k == 2) within(band_error(), .5, "distance from a smooth ramp", "steps");
      free(p); stop();
    }
    static const struct { const char *name; int flat; } grain[] = {{"Light", 13}, {"Medium", 5}, {"Strong", 5}};
    for (int k = 0; k < 3; ++k) {
      start(all[i], 1280, 720, 1280, 720, SET({"grain", grain[k].name}));
      uint8_t *p = encode(flat, 1, &n), *b = encode(black, 1, &n), *w = encode(white, 1, &n), *r = encode(ramp, 1, &n);
      printf("%s grain, %s\n", grain[k].name, all[i].name);
      float lo, hi;
      const double level = all[i].ten ? (502 - 64) / 876. : (126 - 16) / 219.; // what the grey is after coding
      assert(plugin(p, n) == 1); within(fabs(mean() - level) * top, .1, "average brightness moved", "steps");
      assert(plugin(b, n) == 1); range(&lo, &hi); check(hi == 0, "black stays black");
      assert(plugin(w, n) == 1); range(&lo, &hi); check(lo == 1, "white stays white");
      assert(plugin(r, n) == 1); within(longest_flat(), all[i].ten ? grain[k].flat : 48, "longest flat band", "pixels");
      free(p); free(b); free(w); free(r); stop();
    }
    start(all[i], 1280, 720, 1280, 720, SET({"dithering", "Balanced"}, {"temporal", "true"}));
    uint8_t *p = encode(colours, 1, &n);
    assert(plugin(p, n) == 1); float before = 0; for (int x = 0; x < 1000; ++x) before += g(x, 300) * (x % 7);
    assert(plugin(p, n) == 1); float after = 0; for (int x = 0; x < 1000; ++x) after += g(x, 300) * (x % 7);
    check(before != after, "temporal dithering changes the pattern");
    within(error(colours), .8, "smooth colours, error", "of 255");
    free(p); stop();
  }
}
// There may be no HDR screen here, so the presenter is told that there is one.
static void force_hdr(void) {
  view->native_hdr = 1;
  if (view->hdr10_gpu != 1) { assert(SUCCEEDED(blit_open_hdr10(&view->blit, view->dev, 0))); view->hdr10_gpu = 1; }
}
static void part_hdr(void) {
  hdr = 1;
  static const char *up[] = {"FSR1", "MAKO"}, *filter[] = {"Bicubic", "Mitchell", "Lanczos"}, *grain[] = {"Light", "Medium", "Strong"};
  size_t n;
  start(PYRO, 640, 360, 1920, 1080, SET({"upscaler", "FSR1"}));
  uint8_t *p = encode(art, 8, &n);
  stock(p);
  if (view->native_hdr) printf("This screen is in HDR mode\n");
  else check(plugin(p, n) == 0, "left to Tsuki's tone mapping on an SDR screen");
  free(p); stop();
  for (int u = 0; u < 2; ++u) {
    printf("%s, HDR\n", up[u]);
    start(HEVC10, 640, 360, 1920, 1080, SET({"upscaler", up[u]}));
    p = encode(art, 8, &n);
    uint8_t *f = encode(colours, 1, &n);
    stock(p); force_hdr(); stock(p); const double was = error(art);
    assert(plugin(p, n) == 1); within(error(art), was - 1.5, "360p to 1080p, error", "of 255");
    assert(plugin(f, n) == 1); within(error(colours), .8, "smooth colours, error", "of 255");
    free(p); free(f); stop();
  }
  start(HEVC10, 640, 360, 1920, 1080, SET({"upscaler", "LS1"}));
  p = encode(art, 8, &n); stock(p); force_hdr(); check(plugin(p, n) == 0, "LS1 leaves HDR to Tsuki"); free(p); stop();
  for (int k = 0; k < 3; ++k) {
    start(PYRO_444, 1280, 720, 900, 506, SET({"downscaler", filter[k]}));
    p = encode(colours, 1, &n); stock(p); force_hdr(); assert(plugin(p, n) == 1);
    printf("%s, HDR\n", filter[k]); within(error(colours), .8, "smooth colours, error", "of 255");
    free(p); stop();
    start(PYRO, 1280, 720, 1280, 720, SET({"grain", grain[k]}));
    p = encode(flat, 1, &n); uint8_t *b = encode(black, 1, &n), *w = encode(white, 1, &n);
    float lo, hi;
    printf("%s grain, HDR\n", grain[k]);
    stock(p); force_hdr();
    assert(plugin(p, n) == 1); within(fabs(mean() - (502 - 64) / 876.) * 1023, .15, "average brightness moved", "steps");
    assert(plugin(b, n) == 1); range(&lo, &hi); check(hi == 0, "black stays black");
    assert(plugin(w, n) == 1); range(&lo, &hi); check(lo == 1, "white stays white");
    free(p); free(b); free(w); stop();
  }
  start(PYRO, 1280, 720, 1280, 720, SET({"debanding", "Strong"}, {"dithering", "Fast"}));
  p = encode(ramp, 1, &n); stock(p); force_hdr(); assert(plugin(p, n) == 1);
  printf("Strong debanding, HDR\n"); within(longest_flat(), 24, "longest flat band", "pixels");
  free(p); stop();
  hdr = 0;
}
static ULONG held(void) { ID3D11Device_AddRef(view->dev); return ID3D11Device_Release(view->dev); }
static void part_life(void) {
  static const char *up[] = {"FSR1", "MAKO", "LS1", "Off"};
  for (int k = 0; k < 4; ++k) {
    size_t n;
    start(HEVC10, 640, 360, 1280, 720, SET({"upscaler", up[k]}, {"downscaler", "Lanczos"}, {"grain", "Medium"}, {"debanding", "Strong"}));
    drw->base.close(dc); flt->close(fc);
    uint8_t *p = encode(flat, 1, &n);
    put(++id, p, NULL); put(++id, p, NULL);
    ID3D11DeviceContext_ClearState(view->ctx); ID3D11DeviceContext_Flush(view->ctx);
    const ULONG before = held();
    M7DrawOpenV1 o = {.base = {.size = sizeof(o), .settings = SET({"upscaler", up[k]}, {"downscaler", "Lanczos"}, {"grain", "Medium"}, {"debanding", "Strong"}), .width = SW, .height = SH, .format = s.fmt},
                      .device = ml_dxgi_device(view), .backend = M7_DRAW_D3D11};
    ULONG after = 0;
    for (int round = 0; round < 6; ++round) {
      dc = drw->base.open(&o.base); fc = flt->open(&o.base); assert(dc && fc);
      in.effect.context = dc;
      resize(1280, 720); assert(plugin(p, n) == 1);
      resize(320, 180); assert(plugin(p, n) == 1);
      resize(1000, 900); assert(plugin(p, n) == 1);
      flt->close(fc); drw->base.close(dc);
      M7FrameMeta m = tag(++id); assert(flt->filter(&in, p, n, &m) == 0); // the halves can close in any order
      resize(1280, 720); put(++id, p, NULL); put(++id, p, NULL);
      ID3D11DeviceContext_ClearState(view->ctx); ID3D11DeviceContext_Flush(view->ctx);
      if (!round) after = held();
    }
    printf("Upscaler %s: %lu references on the GPU device before, %lu after one round, %lu after six\n", up[k], before, after, held());
    check(held() == after, "opening, resizing and closing leaks nothing");
    free(p); ml_dxgi_close(view); DestroyWindow(window);
  }
  size_t n;
  M7DrawOpenV1 o = {.base = {.size = sizeof(o)}, .device = NULL, .backend = 99};
  check(!drw->base.open(&o.base), "refuses a graphics API it does not know");
  start(PYRO, 640, 360, 1920, 1080, SET({"upscaler", "FSR1"}));
  uint8_t *p = encode(flat, 1, &n);
  put(++id, p, &in); check(in.effect.result == 0, "left to Tsuki when the frame copy is off");
  assert(plugin(p, n) == 1);
  M7FrameMeta none = {0}; TraceSample sample;
  assert(SUCCEEDED(ml_dxgi_submit(view, p, ++id, 0, 0, &none, clock_us(view), &sample, NULL, &in)));
  check(in.effect.result == 1 && fabsf(g(900, 500) - .5f) < .01f, "a picture that Tsuki repeats is scaled too");
  flt->filter(fc, p, n - 2, &none); check(1, "a frame of the wrong size is ignored");
  free(p); stop();
  _putenv("MOONLIGHT_LOSSLESS_SCALING_DLL=C:\\nowhere\\Lossless.dll");
  start(PYRO, 640, 360, 1920, 1080, SET({"upscaler", "LS1"}));
  p = encode(flat, 1, &n); check(plugin(p, n) == 0, "left to Tsuki when LS1 is not installed"); free(p); stop();
}
// Settings that change during a stream have to give the picture of a stream that
// started with them.
typedef struct { uint32_t size; const char *id; void *self; int32_t (*get)(void *, const char *, char *, uint32_t); int32_t (*set)(void *, const char *, const char *); } Live; // live.h
static HMODULE dll;
static void part_live(void) {
  static const char *key[] = {"upscaler", "downscaler", "dithering", "debanding", "grain", "fsr1_sharpness", "mako_sharpness", "ls1_sharpness"};
  static const char *set[][8] = {
    {"Off", "Off", "Off", "Off", "Off", "20", "80", "0"}, {"FSR1", "Off", "Off", "Off", "Off", "20", "80", "0"}, {"FSR1", "Off", "Off", "Off", "Off", "100", "80", "0"},
    {"FSR1", "Off", "Balanced", "Off", "Off", "100", "80", "0"}, {"MAKO", "Off", "Balanced", "Off", "Off", "100", "80", "0"}, {"MAKO", "Off", "Off", "Off", "Off", "100", "10", "0"},
    {"FSR1", "Off", "Fast", "Off", "Off", "0", "10", "0"}, {"LS1", "Off", "Off", "Off", "Off", "0", "10", "0"}, {"LS1", "Off", "Off", "Off", "Off", "0", "10", "75"},
    {"LS1", "Off", "Fast", "Off", "Off", "0", "10", "75"}, {"Off", "Bicubic", "Off", "Off", "Off", "20", "80", "0"}, {"Off", "Lanczos", "Off", "Off", "Off", "20", "80", "0"},
    {"Off", "Mitchell", "Balanced", "Off", "Off", "20", "80", "0"}, {"Off", "Mitchell", "Off", "Off", "Strong", "20", "80", "0"}, {"Off", "Off", "Off", "Off", "Off", "20", "80", "0"}};
  const Live *live = ((const Live *(*)(void))(void *)GetProcAddress(dll, "tsuki_live_v1"))();
  uint32_t (*state)(void) = (void *)GetProcAddress(dll, "tsuki_scaler_state_v1");
  char text[64];
  check(live->get(live->self, key[0], text, 64) == -1 && state() == 0, "no settings without a stream");
  const int n = sizeof(set) / sizeof(*set);
  float *fresh[32]; int ran[32];
#define ALL(k) SET({key[0], set[k][0]}, {key[1], set[k][1]}, {key[2], set[k][2]}, {key[3], set[k][3]}, {key[4], set[k][4]}, {key[5], set[k][5]}, {key[6], set[k][6]}, {key[7], set[k][7]})
  size_t bytes;
  uint8_t *p = NULL;
  const int small = 10; // from here on the window is smaller than the stream
  for (int k = 0; k < n; ++k) {
    start(HEVC10, 640, 360, k < small ? 960 : 480, k < small ? 540 : 270, ALL(k));
    if (!p) p = encode(art, 4, &bytes);
    ran[k] = plugin(p, bytes);
    fresh[k] = malloc((size_t)shown_w * shown_h * sizeof(*seen)); memcpy(fresh[k], seen, (size_t)shown_w * shown_h * sizeof(*seen));
    stop();
  }
  start(HEVC10, 640, 360, 960, 540, ALL(0));
  plugin(p, bytes);
  check((state() & 7) == 1, "says that the picture is enlarged");
  double slowest = 0;
  for (int round = 0; round < 2; ++round) for (int k = 0; k < n; ++k) {
    if (k == 0) resize(960, 540);
    if (k == small) resize(480, 270);
    int changes = 0;
    for (int i = 0; i < 8; ++i) { live->get(live->self, key[i], text, 64); changes += strcmp(text, set[k][i]) != 0; check(live->set(live->self, key[i], set[k][i]) == 1, "takes the change") ; }
    if (changes) check(drw->redraw(dc, 0) == 1, "asks for a new picture");
    const int did = plugin(p, bytes);
    slowest = fmax(slowest, in.effect.cpu_us / 1000.);
    check(did == ran[k] && !drw->redraw(dc, 0) && !memcmp(fresh[k], seen, (size_t)shown_w * shown_h * sizeof(*seen)), "the same picture as a stream that starts that way");
  }
  check((state() & 7) == 2, "says that the picture is reduced");
  live->set(live->self, "debanding", "Strong"); check(plugin(p, bytes) == 1, "debanding starts");
  live->set(live->self, "debanding", "Off"); check(plugin(p, bytes) == 0 && !memcmp(fresh[n - 1], seen, (size_t)shown_w * shown_h * sizeof(*seen)), "and stops");
  check(live->set(live->self, "nothing", "1") == 0, "refuses what it doesn't know");
  printf("  the slowest frame after a change took %.2f ms\n", slowest);
  for (int k = 0; k < n; ++k) free(fresh[k]);
  free(p); stop();
}
static int by_value(const void *a, const void *b) { return (*(const double *)a > *(const double *)b) - (*(const double *)a < *(const double *)b); }
static void part_cost(void) {
  static const struct { const char *name; int w, h, ow, oh; M7SettingV1 set[3]; } cost[] = {
    {"FSR1 1440p to 4K", 2560, 1440, 3840, 2160, {{"upscaler", "FSR1"}}}, {"MAKO 1440p to 4K", 2560, 1440, 3840, 2160, {{"upscaler", "MAKO"}}},
    {"LS1 1440p to 4K", 2560, 1440, 3840, 2160, {{"upscaler", "LS1"}}}, {"FSR1 1080p to 1440p", 1920, 1080, 2560, 1440, {{"upscaler", "FSR1"}}},
    {"Lanczos 4K to 1440p", 3840, 2160, 2560, 1440, {{"downscaler", "Lanczos"}}},
    {"Grain 4K", 3840, 2160, 3840, 2160, {{"grain", "Medium"}}}, {"Deband 4K", 3840, 2160, 3840, 2160, {{"debanding", "Medium"}, {"dithering", "Fast"}}}};
  printf("%-22s %14s %14s %14s   (median of 60, 10-bit 4:2:0)\n", "", "copy CPU ms", "effect CPU ms", "effect GPU ms");
  for (int k = 0; k < 7; ++k) {
    size_t n; double copy[60], cpu[60], gpu[60]; int gn = 0;
    start(PYRO, cost[k].w, cost[k].h, cost[k].ow, cost[k].oh, cost[k].set);
    uint8_t *p = encode(ramp, 1, &n);
    for (int i = 0; i < 70; ++i) {
      const uint64_t t = clock_us(view);
      keep(++id, p, n);
      const double took = clock_us(view) - t;
      in.effect.gpu_us = 0; put(id, p, &in); assert(in.effect.result == 1);
      if (i < 10) continue;
      copy[i - 10] = took; cpu[i - 10] = in.effect.cpu_us; if (in.effect.gpu_us) gpu[gn++] = in.effect.gpu_us;
    }
    qsort(copy, 60, sizeof(*copy), by_value); qsort(cpu, 60, sizeof(*cpu), by_value); qsort(gpu, gn, sizeof(*gpu), by_value);
    printf("%-22s %14.2f %14.2f %14.2f\n", cost[k].name, copy[30] / 1000, cpu[30] / 1000, gn ? gpu[gn / 2] / 1000 : -1);
    free(p); stop();
  }
}
int main(int argc, char **argv) {
  assert(argc == 3);
  WNDCLASSW wc = {.lpfnWndProc = DefWindowProcW, .lpszClassName = L"m7-draw-test"};
  RegisterClassW(&wc);
  setvbuf(stdout, NULL, _IONBF, 0);
  dll = LoadLibraryA(argv[1]);
  assert(dll);
  M7GetProviderV1 get = (M7GetProviderV1)(void *)GetProcAddress(dll, "m7_get_provider_v1");
  flt = get("video-filter/1"); drw = (const M7DrawMediaV1 *)get("video-draw/1");
  assert(flt && drw && !get("audio-output/1"));
  static const struct { const char *name; void (*run)(void); } parts[] = {{"colour", part_colour}, {"up10", part_up10}, {"up8", part_up8}, {"up444", part_up444}, {"down", part_down},
    {"effects", part_effects}, {"hdr", part_hdr}, {"life", part_life}, {"live", part_live}, {"cost", part_cost}};
  for (int i = 0; i < 10; ++i) if (!strcmp(parts[i].name, argv[2])) { parts[i].run(); return failed; }
  return 2;
}
