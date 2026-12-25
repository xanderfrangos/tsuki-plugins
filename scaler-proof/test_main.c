static int SW, SH, ten;
static uint8_t *pic(double (*luma)(int, int), size_t *n) { // neutral grey picture, luma in 0..1
  *n = (size_t)SW * SH * 3 / 2 * (ten ? 2 : 1); uint8_t *p = malloc(*n);
  for (size_t i = 0; i < (size_t)SW * SH * 3 / 2; ++i) { int grey = i < (size_t)SW * SH; double v = grey ? luma(i % SW, i / SW) : 0;
    if (ten) ((uint16_t *)p)[i] = grey ? (uint16_t)lround(64 + 876 * v) : 512; else p[i] = grey ? (uint8_t)lround(16 + 219 * v) : 128; }
  return p;
}
static float g(int x, int y);
static double edge(int x, int y) { (void)y; return x < SW / 2 ? .2 : .8; }
static double stripes(int x, int y) { (void)y; return x & 1 ? .9 : .1; }
static double ramp(int x, int y) { (void)y; return .25 + (x / 48) * 1. / 219; } // one 8-bit step every 48 pixels
static double art_at(double u, double v) { // rings and thin slanted lines, in picture coordinates 0..640
  double r = hypot(u - 200, v - 180), a = fmod(r, 14) < 5 && r < 150 ? .85 : .15; double l = fabs(fmod(u * .94 + v * .34, 17) - 8); if (u > 380) a = l < 1.6 ? .9 : .2; return a; }
static double cover(double x, double y, double size) { double s = 0; for (int j = 0; j < 8; ++j) for (int i = 0; i < 8; ++i) s += art_at((x + (i + .5) / 8) * size, (y + (j + .5) / 8) * size); return s / 64; }
static double art(int x, int y) { return cover(x, y, 640. / SW); }
static double m_truth(void) { double q = 0; for (UINT y = 0; y < shown_h; y += 3) for (UINT x = 0; x < shown_w; x += 3) { double e = g(x, y) - cover(x, y, 640. / shown_w); q += e * e; } return sqrt(q / ((shown_w / 3) * (shown_h / 3))) * 255; }
static double flat(int x, int y) { (void)x; (void)y; return .5; }
static double blackp(int x, int y) { (void)x; (void)y; return 0; }
static double whitep(int x, int y) { (void)x; (void)y; return 1; }
static const M7MediaV1 *flt; static const M7DrawMediaV1 *drw; static void *fc, *dc; static DrawInputs in; static const char *grain = "0", *variant = "2";
static void start(int fmt, int sw, int sh, int ow, int oh, const char *mode) {
  SW = sw; SH = sh; window = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"m7-draw-test", L"proof", WS_POPUP | WS_VISIBLE, -20000, -20000, ow, oh, NULL, NULL, NULL, NULL); assert(window);
  const uint8_t layout[6] = {130, 1, 2, 3, 0, 0};
  view = ml_dxgi_open(NULL, fmt, 0, NULL, NULL, sw, sh, 60, 0, 0, 0, layout, NULL, 0); assert(view); ten = view->ten;
  M7SettingV1 *s = calloc(4, sizeof *s); s[0].key = "mode"; s[0].value = mode; s[1].key = "grain"; s[1].value = grain; s[2].key = "variant"; s[2].value = variant;
  M7DrawOpenV1 o = {.base = {.size = sizeof o, .settings = s, .width = sw, .height = sh, .format = fmt}, .device = ml_dxgi_device(view), .backend = M7_DRAW_D3D11};
  M7OpenV1 fo = o.base; fo.size = sizeof fo; fc = flt->open(&fo); dc = drw->base.open(&o.base); assert(fc && dc);
  in = (DrawInputs){.effect = {.context = dc, .id = "core.video-draw.scaler", .run = drw->effect}, .view = {{0, 0, 1, 1}, {0, 0, 1, 1}}};
}
static void stop(void) { drw->base.close(dc); flt->close(fc); ml_dxgi_close(view); DestroyWindow(window); }
static M7FrameMeta tag(uint64_t id) { return (M7FrameMeta){.tags = {(uint32_t)id, (uint32_t)id * 1500, 1, 0}}; }
static void keep(uint64_t id, uint8_t *p, size_t n) { M7FrameMeta m = tag(id); assert(flt->filter(fc, p, n, &m) == 0); }
static float g(int x, int y) { return green[y * shown_w + x]; }
static int blur(void) { int n = 0; for (UINT x = 0; x < shown_w; ++x) { float v = g(x, shown_h / 2); n += v > .26f && v < .74f; } return n; }
static double wobble(void) { double a = 0, q = 0; int n = 0; for (UINT x = 8; x < shown_w - 8; ++x, ++n) { double v = g(x, shown_h / 2); a += v; q += v * v; } a /= n; return sqrt(fmax(q / n - a * a, 0)); }
static double band_error(void) { // 16x16 averages against the smooth ramp the picture stands for, in 8-bit steps
  double worst = 0; for (int x = 80; x + 80 < (int)shown_w; x += 8) { double a = 0; for (int j = 0; j < 16; ++j) for (int i = 0; i < 16; ++i) a += g(x + i - 8, shown_h / 2 + j - 8);
    double want = .25 + ((x - .5 + .5) / 48. - .5) / 219; double e = fabs(a / 256 - want) * 219; if (e > worst) worst = e; } return worst; }
static int longest_flat(void) { int best = 0, run = 1; for (UINT x = 81; x + 80 < shown_w; ++x) { run = g(x, shown_h / 2) == g(x - 1, shown_h / 2) ? run + 1 : 1; if (run > best) best = run; } return best; }
static void dump(const char *what, const char *who) { // a 480x270 crop as PGM
  char f[80]; snprintf(f, sizeof f, "build/out_%d_%.4s_%s.pgm", ten, what, who); FILE *o = fopen(f, "wb"); int x0 = shown_w * .45, y0 = shown_h * .3; fprintf(o, "P5 480 200 255\n"); for (int y = 0; y < 200; ++y) for (int x = 0; x < 480; ++x) fputc((int)lroundf(g(x0 + x > (int)shown_w - 1 ? (int)shown_w - 1 : x0 + x, y0 + y) * 255), o); fclose(o); }
static void both(double (*luma)(int, int), const char *what, double (*measure)(void), const char *unit) {
  size_t n; uint8_t *p = pic(luma, &n); submit(1, p, 1, 0, 0, NULL); double a = measure(); dump(what, "stock");
  keep(2, p, n); submit(2, p, 1, 0, 0, &in); assert(in.ran && in.effect.result == 1); double b = measure(); dump(what, "plugin");
  printf("%-34s stock %8.3f   plugin %8.3f   %s\n", what, a, b, unit); free(p);
}
static double mean(void) { double a = 0; for (UINT i = 0; i < shown_w * shown_h; ++i) a += green[i]; return a / (shown_w * shown_h); }
static double spread(void) { double m = mean(), q = 0; for (UINT i = 0; i < shown_w * shown_h; ++i) q += (green[i] - m) * (green[i] - m); return sqrt(q / (shown_w * shown_h)); }
static void range(float *a, float *b) { *a = 2; *b = -1; for (UINT i = 0; i < shown_w * shown_h; ++i) { if (green[i] < *a) *a = green[i]; if (green[i] > *b) *b = green[i]; } }
static double m_blur(void) { return blur(); }
static double m_flat(void) { return longest_flat(); }
int main(int argc, char **argv) {
  WNDCLASSW wc = {.lpfnWndProc = DefWindowProcW, .lpszClassName = L"m7-draw-test"}; RegisterClassW(&wc);
  setvbuf(stdout, NULL, _IONBF, 0);
  HMODULE dll = LoadLibraryA("build\\scaler.dll"); assert(dll); M7GetProviderV1 get = (M7GetProviderV1)(void *)GetProcAddress(dll, "m7_get_provider_v1");
  flt = get("video-filter/1"); drw = (const M7DrawMediaV1 *)get("video-draw/1"); assert(flt && drw);
  const int fmts[2] = {0x40000, 0x0001}; const char *names[2] = {"10-bit PyroWave", "8-bit H.264"}; assert(argc == 3); const char part = argv[1][0]; const int only = atoi(argv[2]); size_t n;
  for (int k = 0; k < 2; ++k) { if (k != only || part == 'c') continue;
    printf("== %s stream\n", names[k]);
    static const char *up[3][2] = {{"FSR1", "1"}, {"MAKO", "4"}, {"LS1", "5"}};
    for (int u = 0; u < 3 && part == 'u'; ++u) { char t[60];
      start(fmts[k], 640, 360, 1920, 1080, up[u][1]); snprintf(t, sizeof t, "%s 3x, error vs true picture", up[u][0]); both(art, t, m_truth, "RMS of 255");
      uint8_t *A = pic(edge, &n), *B = pic(flat, &n); keep(10, A, n); keep(11, B, n); submit(10, A, 1, 0, 0, &in); int ok = g(100, 500) < .3f && g(1800, 500) > .7f;
      submit(11, B, 1, 0, 0, &in); ok &= fabsf(g(100, 500) - .5f) < .01f && fabsf(g(1800, 1000) - .5f) < .01f; printf("   flat grey kept, late picture matched: %s\n", ok ? "yes" : "NO"); 
      SetWindowPos(window, NULL, 0, 0, 1600, 1200, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); keep(12, A, n); submit(12, A, 1, 0, 0, &in);
      printf("   4:3 window: bars %.2f / %.2f, picture %.2f / %.2f\n", g(100, 20), g(100, 1180), g(100, 600), g(1500, 600)); stop();
      start(fmts[k], 1280, 720, 1920, 1080, up[u][1]); snprintf(t, sizeof t, "%s 1.5x, error vs true picture", up[u][0]); both(art, t, m_truth, "RMS of 255"); stop(); }
    if (part == 'd') { start(fmts[k], 1280, 720, 900, 506, "2"); both(stripes, "Lanczos3 1.42x down, flicker", wobble, "std dev, lower is better"); stop();
      start(fmts[k], 1280, 720, 1280, 720, "3"); both(ramp, "Deband+dither, longest flat run", m_flat, "pixels"); both(ramp, "Deband+dither, ramp error", band_error, "8-bit steps"); stop(); }
    static const char *gr[4][2] = {{"off", "0"}, {"light", "0.5"}, {"medium", "1.5"}, {"strong", "2.5"}};
    for (int u = 0; u < 4 && part == 'g'; ++u) { grain = gr[u][1]; start(fmts[k], 1280, 720, 1280, 720, "6"); uint8_t *p = pic(flat, &n), *b = pic(blackp, &n), *w = pic(whitep, &n), *z = pic(ramp, &n);
      submit(1, p, 1, 0, 0, NULL); double base = mean(); keep(2, p, n); submit(2, p, 1, 0, 0, &in); double lv = ten ? 1023 : 255; float lo, hi; range(&lo, &hi);
      printf("Grain %-7s average moved %+.3f steps, noise %.2f steps rms, range %.0f to %.0f steps", gr[u][0], (mean() - base) * lv, spread() * lv, (lo - base) * lv, (hi - base) * lv);
      keep(3, b, n); submit(3, b, 1, 0, 0, &in); range(&lo, &hi); int bk = hi == 0; keep(4, w, n); submit(4, w, 1, 0, 0, &in); range(&lo, &hi); printf(", black %s, white %s", bk ? "exact" : "CHANGED", lo == 1 ? "exact" : "CHANGED");
      keep(5, z, n); submit(5, z, 1, 0, 0, &in); printf(", longest flat run %d\n", longest_flat()); if (u == 3) dump("Grain", "strong"); if (!u) dump("Grain", "off"); stop(); }
    grain = "0";
  }
  if (part != 'c') return 0;
  printf("== LS1 sharpness variants, 640x360 to 1080p, 10-bit\n"); static const char *vs[5] = {"0", "1", "2", "3", "4"};
  for (int v = 0; v < 5; ++v) { variant = vs[v]; start(0x40000, 640, 360, 1920, 1080, "5"); uint8_t *p = pic(art, &n); keep(1, p, n); submit(1, p, 1, 0, 0, &in); assert(in.effect.result == 1); printf("variant %d error %.2f\n", v, m_truth()); stop(); } variant = "2";
  printf("== cost, 1440p to 4K unless noted, 10-bit\n");
  static const char *cost[6][2] = {{"FSR1", "1"}, {"MAKO", "4"}, {"LS1", "5"}, {"Lanczos 4K to 1440p", "2"}, {"Grain 4K", "6"}, {"Deband 4K", "3"}};
  for (int k = 0; k < 6; ++k) { grain = "1.5"; int same = k >= 3, dn = k == 3; start(0x40000, same ? 3840 : 2560, same ? 2160 : 1440, dn ? 2560 : 3840, dn ? 1440 : 2160, cost[k][1]); uint8_t *p = pic(ramp, &n); double c = 0, f = 0, gp = 0; int gn = 0, N = 60;
    for (int i = 0; i < N; ++i) { uint64_t t = clock_us(view); keep(100 + i, p, n); f += clock_us(view) - t; in.effect.gpu_us = 0; submit(100 + i, p, 1, 0, 0, &in); c += in.effect.cpu_us; if (in.effect.gpu_us) { gp += in.effect.gpu_us; ++gn; } }
    printf("%-20s copy %.2f ms, effect CPU %.2f ms, GPU %.2f ms (%d samples)\n", cost[k][0], f / N / 1000, c / N / 1000, gn ? gp / gn / 1000 : -1, gn); stop(); }
  return 0;
}
