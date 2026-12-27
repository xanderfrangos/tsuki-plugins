// scaler-test PLUGIN.dll PART
// Runs the scaler plugin in Tsuki's real Windows presenter and measures what is
// shown. Parts: colour up10 up8 up444 down effects hdr life live cost. Prints a line per check and
// exits with 1 if any is out of bounds. The windows are off screen.
#include <math.h>

static const M7MediaV1 *flt;
static const M7DrawMediaV1 *drw;
static void *fc, *dc;
static DrawInputs in;
static int failed;
static uint64_t id;
#include "scenes.h"

static void check(int ok, const char *what) { printf("  %s: %s\n", what, ok ? "yes" : "NO  <-- FAILED"); failed |= !ok; }
static void within(double value, double most, const char *what, const char *unit) {
  printf("  %-46s %8.3f %s (at most %g)%s\n", what, value, unit, most, value <= most ? "" : "  <-- FAILED");
  failed |= !(value <= most);
}

static M7FrameMeta tag(uint64_t n) {
  return (M7FrameMeta){.tags = {(uint32_t)n, (uint32_t)n * 1500, 1u | (full_range ? 2u : 0), (uint32_t)hdr}, .reassembled_us = 1, .decode_submit_us = 1};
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
