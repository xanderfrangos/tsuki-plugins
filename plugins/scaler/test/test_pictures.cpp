// The finished scaler plugin on a test screen, with Direct3D, OpenGL or Vulkan.
// Every picture has the same limits as in test_main.c, which runs it in Tsuki's
// Windows presenter.
//   TSUKI_TEST_SAVE=folder     also writes what was shown
//   TSUKI_TEST_COMPARE=folder  and compares it to what another system wrote
#include <SDL.h>
#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
#include "test_screen.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

static float (*seen)[3];
static int shown_w, shown_h;
#include "scenes.h"
#include "live.h"

static const M7MediaV1 *half;
static const M7DrawMediaV1 *api;
static const TsukiLiveV1 *settingsOf;
static uint32_t (*stateOf)();
using Set = std::vector<M7SettingV1>;
static bool ls1; // Lossless Scaling is there
struct Freer { void operator()(void *p) const { std::free(p); } };
struct Yuv { std::unique_ptr<uint8_t, Freer> bytes; size_t size = 0; };
static Yuv coded(Scene scene, int grid) { Yuv y; y.bytes.reset(encode(scene, grid, &y.size)); return y; }

static void within(double value, double most, const char *what) {
  std::printf("  %-52s %8.3f (at most %g)\n", what, value, most);
  check(value <= most, what);
}

struct Session {
  TestScreen screen;
  void *draws = nullptr, *copies = nullptr;
  std::vector<float> all;
  uint32_t number = 0;
  float place[4] = {0, 0, 1, 1};
  static bool deep(const Stream &one) { return one.ten != 0; }
  Session(const Stream &one, int sw, int sh, int ow, int oh, Set set, int bits = 0) : screen(ow, oh, bits ? bits == 10 : deep(one)) {
    s = one; SW = sw; SH = sh;
    set.push_back({nullptr, nullptr});
    M7DrawOpenV1 o{};
    o.base.settings = set.data(); o.base.width = uint32_t(sw); o.base.height = uint32_t(sh); o.base.format = uint32_t(s.fmt);
    screen.lend(o);
    M7OpenV1 f = o.base; f.size = sizeof(f);
    if (screen.ready()) { copies = half->open(&f); draws = api->base.open(&o.base); }
    check(draws && copies, "opens");
    if (!draws) std::exit(finish("scaler pictures"));
  }
  ~Session() { screen.finish(); api->base.close(draws); half->close(copies); }
  M7FrameMeta tag(uint32_t n) const { M7FrameMeta m{}; m.tags[0] = n; m.tags[1] = n * 1500; m.tags[2] = 1u | (full_range ? 2u : 0); m.tags[3] = uint32_t(hdr); m.reassembled_us = m.decode_submit_us = 1; return m; }
  void keep(uint32_t n, const Yuv &y) { const M7FrameMeta m = tag(n); check(!half->filter(copies, y.bytes.get(), y.size, &m), "takes a frame"); }
  int show(const M7FrameMeta &m, bool pqScreen) {
    M7DrawFrameV1 f{};
    screen.lend(f);
    f.frame = &m; f.id = number; f.colour = pqScreen ? M7_COLOUR_PQ_BT2020 : M7_COLOUR_SRGB;
    f.picture = {{0, 0, 1, 1}, {place[0], place[1], place[2], place[3]}};
    return api->effect(draws, &f);
  }
  void look() { all = screen.colours(); seen = reinterpret_cast<float (*)[3]>(all.data()); shown_w = screen.W; shown_h = screen.H; }
  int show(uint32_t n) { const int did = show(tag(n), hdr != 0); if (did == 1) look(); return did; }
  int play(const Yuv &y) { keep(++number, y); return show(number); }
};

static void compare(const Session &on, const std::string &name) {
  const char *save = std::getenv("TSUKI_TEST_SAVE"), *with = std::getenv("TSUKI_TEST_COMPARE");
  const double top = on.screen.ten ? 1023 : 255;
  std::vector<uint16_t> ours(on.all.size()), other(on.all.size());
  for (size_t i = 0; i < ours.size(); ++i) ours[i] = uint16_t(std::lround(on.all[i] * top));
  if (FILE *f = save ? std::fopen((std::string(save) + "/" + name).c_str(), "wb") : nullptr) { std::fwrite(ours.data(), 2, ours.size(), f); std::fclose(f); }
  if (!with) return;
  FILE *f = std::fopen((std::string(with) + "/" + name).c_str(), "rb");
  const bool there = f && std::fread(other.data(), 2, other.size(), f) == other.size();
  if (f) std::fclose(f);
  check(there, "the other system's picture is there");
  if (!there) return;
  double most = 0; size_t off = 0;
  for (size_t i = 0; i < other.size(); ++i) { const double d = std::abs(int(other[i]) - int(ours[i])); most = std::fmax(most, d); off += d > 0; }
  std::printf("  = %-34s differs by at most %.0f of %.0f, in %.3f%% of values\n", name.c_str(), most, top, 100. * double(off) / double(other.size()));
}

static std::vector<Stream> streams(std::initializer_list<Stream> all) { // Tsuki only uses OpenGL for 8 bits
  std::vector<Stream> v;
  for (const Stream &one : all) if (!one.ten || !std::getenv("TSUKI_TEST_OPENGL")) v.push_back(one);
  return v;
}

static void colour() {
  int n = 0;
  for (const Stream &one : streams({H264, H264_444, HEVC10, HEVC10_444, PYRO, PYRO_444})) for (full_range = 0; full_range < 2; ++full_range) {
    Session on(one, 640, 360, 640, 360, {{"upscaler", "Off"}, {"dithering", "Fast"}});
    std::printf("%s, %s range\n", one.name, full_range ? "full" : "limited");
    const std::string name = std::to_string(one.fmt) + "-" + std::to_string(n++ % 2);
    check(on.play(coded(colours, 1)) == 1, "draws"); within(error(colours), one.ten ? .75 : 1, "smooth colours, error of 255"); // dithering to 8 bits adds some
    compare(on, "colour" + name);
    check(on.play(coded(bars, 4)) == 1, "draws"); within(error(bars), one.full ? 2 : 14.5, "colour edges, error of 255");
    compare(on, "edges" + name);
  }
  full_range = 0;
}
static void enlarge() {
  static const struct { const char *name; double large, small; } up[] = {{"FSR1", 10.6, 3.2}, {"MAKO", 13.8, 4.5}, {"LS1", 8.9, 3.0}};
  for (const Stream &one : streams({PYRO, H264, HEVC10_444})) for (const auto &u : up) {
    if (u.name[0] == 'L' && !ls1) continue;
    const Set set{{"upscaler", u.name}, {"fsr1_sharpness", "90"}, {"mako_sharpness", "50"}, {"ls1_sharpness", "50"}};
    std::printf("%s, %s\n", u.name, one.name);
    {
      Session on(one, 640, 360, 1920, 1080, set);
      check(on.play(coded(art, 8)) == 1, "draws"); within(error_as_proof(art), u.large, "360p to 1080p, error of 255");
      compare(on, std::string(u.name) + std::to_string(one.fmt));
      check((stateOf() & 7) == 1, "says that the picture is enlarged");
      // Two frames decoded before either is drawn
      const Yuv a = coded(split, 1), b = coded(flat, 1);
      on.keep(on.number + 1, a); on.keep(on.number + 2, b);
      check(on.show(++on.number) == 1 && g(100, 500) < .3f && g(1800, 500) > .7f, "a frame drawn late is the right one");
      check(on.show(++on.number) == 1 && std::fabs(g(100, 500) - .5f) < .01f && std::fabs(g(1800, 1000) - .5f) < .01f, "and the one after it");
      // Every place the picture can go, while frames before it are still being drawn
      const float places[][4] = {{.125f, 0, .75f, 1}, {0, .25f, 1, .5f}, {.05f, .1f, .8f, .8f}, {0, 0, 1, 1}, {.125f, 0, .75f, 1}};
      for (const auto &p : places) {
        std::copy_n(p, 4, on.place);
        const int left = int(std::lround(p[0] * 1920)), top = int(std::lround(p[1] * 1080)), w = int(std::lround(p[2] * 1920)), h = int(std::lround(p[3] * 1080));
        check(on.play(a) == 1, "draws there");
        bool black = true, right = true;
        for (int y = 0; y < 1080; y += 7) for (int x = 0; x < 1920; x += 7) if (x < left || x >= left + w || y < top || y >= top + h) black &= g(x, y) == 0;
        const int in = u.name[0] == 'L' ? 12 : 0; // LS1 changes the very corners, on Windows too
        for (int y = top + in; y < top + h; y += h - 1 - 2 * in) right &= std::fabs(g(left + in, y) - .2f) < .02f && std::fabs(g(left + w - 1 - in, y) - .8f) < .02f;
        check(black && right, "the whole picture with black around it");
      }
    }
    Session on(one, 1280, 720, 1920, 1080, set);
    check(on.play(coded(art, 8)) == 1, "draws"); within(error_as_proof(art), u.small, "720p to 1080p, error of 255");
  }
}
// The top left of the stream is the top left of the window
static void corner(double u, double v, double *c) { grey(c, u < .3 && v < .2 ? .9 : u > .8 && v < .2 ? .6 : .1); }
static void upright() {
  for (const char *up : {"FSR1", "MAKO", "Off", "LS1"}) {
    if (up[0] == 'L' && !ls1) continue;
    Session on(H264, 640, 360, 960, 540, {{"upscaler", up}, {"dithering", "Fast"}});
    check(on.play(coded(corner, 1)) == 1 && g(20, 20) > .85f && std::fabs(g(940, 20) - .6f) < .02f && g(20, 520) < .15f && g(940, 520) < .15f, "the right way up");
  }
  Session on(H264, 640, 360, 480, 270, {{"downscaler", "Lanczos"}});
  check(on.play(coded(corner, 1)) == 1 && g(20, 20) > .85f && std::fabs(g(460, 20) - .6f) < .02f && g(20, 250) < .15f, "the right way up when reduced");
}
static void reduce() {
  static const struct { const char *name; double most; } filter[] = {{"Bicubic", .01}, {"Mitchell", .06}, {"Lanczos", .004}};
  for (const Stream &one : streams({PYRO, H264})) for (const auto &k : filter) {
    Session on(one, 1280, 720, 900, 506, {{"downscaler", k.name}});
    std::printf("%s, %s\n", k.name, one.name);
    check(on.play(coded(stripes, 1)) == 1, "draws"); within(wobble(), k.most, "720p to 506p, stripes that become a pattern");
    check(on.play(coded(colours, 1)) == 1, "draws"); within(error(colours), .8, "smooth colours, error of 255");
    compare(on, std::string(k.name) + std::to_string(one.fmt));
    check((stateOf() & 7) == 2, "says that the picture is reduced");
  }
}
static void effects() {
  for (const Stream &one : streams({PYRO, H264})) {
    const double top = one.ten ? 1023 : 255;
    for (const char *level : {"Light", "Medium", "Strong", "Grain only"}) {
      Session on(one, 1280, 720, 1280, 720, {{"debanding", level}, {"dithering", "Fast"}});
      std::printf("Debanding %s, %s\n", level, one.name);
      check(on.play(coded(ramp, 1)) == 1, "draws"); within(longest_flat(), 24, "longest flat band, pixels");
      if (level[0] == 'M' || level[0] == 'S') within(band_error(), .5, "distance from a smooth ramp, steps");
      compare(on, std::string("deband-") + level[0] + std::to_string(one.fmt));
    }
    static const struct { const char *name; int flat; } grain[] = {{"Light", 13}, {"Medium", 5}, {"Strong", 5}};
    for (const auto &k : grain) {
      Session on(one, 1280, 720, 1280, 720, {{"grain", k.name}});
      std::printf("%s grain, %s\n", k.name, one.name);
      float lo, hi;
      const double level = one.ten ? (502 - 64) / 876. : (126 - 16) / 219.; // what the grey is after coding
      check(on.play(coded(flat, 1)) == 1, "draws"); within(std::fabs(mean() - level) * top, .1, "average brightness moved, steps");
      check(on.play(coded(black, 1)) == 1, "draws"); range(&lo, &hi); check(hi == 0, "black stays black");
      check(on.play(coded(white, 1)) == 1, "draws"); range(&lo, &hi); check(lo == 1, "white stays white");
      check(on.play(coded(ramp, 1)) == 1, "draws"); within(longest_flat(), one.ten ? k.flat : 48, "longest flat band, pixels");
      compare(on, std::string("grain-") + k.name + std::to_string(one.fmt));
    }
    Session on(one, 1280, 720, 1280, 720, {{"dithering", "Balanced"}, {"temporal", "true"}});
    const Yuv y = coded(colours, 1);
    check(on.play(y) == 1, "draws"); const std::vector<float> before = on.all;
    check(on.play(y) == 1 && before != on.all, "temporal dithering changes the pattern"); within(error(colours), .8, "smooth colours, error of 255");
  }
#ifndef _WIN32
  if (streams({PYRO}).empty()) return;
  // A 10-bit stream on an 8-bit surface, which Tsuki has on many screens
  Session on(PYRO, 1280, 720, 1280, 720, {{"dithering", "Balanced"}}, 8);
  std::printf("10 bits on an 8-bit surface\n");
  check(on.play(coded(colours, 1)) == 1, "draws"); within(error(colours), .8, "smooth colours, error of 255");
  check(on.play(coded(flat, 1)) == 1, "draws"); within(std::fabs(mean() - .5) * 255, .05, "average brightness moved, steps");
  float lo, hi; range(&lo, &hi); check(lo < hi && hi - lo < 1.5f / 255, "dithers between two 8-bit steps");
#endif
}
static void highRange() {
  if (streams({PYRO}).empty()) return;
  hdr = 1;
  for (const char *up : {"FSR1", "MAKO"}) {
    Session on(HEVC10, 640, 360, 1920, 1080, {{"upscaler", up}});
    std::printf("%s, HDR\n", up);
    const Yuv y = coded(art, 8);
    on.keep(++on.number, y); check(on.show(on.tag(on.number), false) == 0, "left to Tsuki's tone mapping on an SDR screen");
    check(on.play(y) == 1, "draws"); within(error(art), 13, "360p to 1080p, error of 255");
    compare(on, std::string("hdr-") + up);
    check(on.play(coded(colours, 1)) == 1, "draws"); within(error(colours), .8, "smooth colours, error of 255");
  }
  { Session on(HEVC10, 640, 360, 1920, 1080, {{"upscaler", "LS1"}}); check(on.play(coded(flat, 1)) == 0, "LS1 leaves HDR to Tsuki"); }
  static const char *filter[] = {"Bicubic", "Mitchell", "Lanczos"}, *grain[] = {"Light", "Medium", "Strong"};
  for (int k = 0; k < 3; ++k) {
    { Session on(PYRO_444, 1280, 720, 900, 506, {{"downscaler", filter[k]}});
      std::printf("%s, HDR\n", filter[k]); check(on.play(coded(colours, 1)) == 1, "draws"); within(error(colours), .8, "smooth colours, error of 255");
      compare(on, std::string("hdr-") + filter[k]); }
    Session on(PYRO, 1280, 720, 1280, 720, {{"grain", grain[k]}});
    float lo, hi;
    std::printf("%s grain, HDR\n", grain[k]);
    check(on.play(coded(flat, 1)) == 1, "draws"); within(std::fabs(mean() - (502 - 64) / 876.) * 1023, .15, "average brightness moved, steps");
    compare(on, std::string("hdr-grain-") + grain[k]);
    check(on.play(coded(black, 1)) == 1, "draws"); range(&lo, &hi); check(hi == 0, "black stays black");
    check(on.play(coded(white, 1)) == 1, "draws"); range(&lo, &hi); check(lo == 1, "white stays white");
  }
  hdr = 0;
}
// Settings that change during a stream give the picture of a stream that started with them.
static void changes() {
  static const char *key[] = {"upscaler", "downscaler", "dithering", "debanding", "grain", "fsr1_sharpness", "mako_sharpness", "ls1_sharpness"};
  static const char *set[][8] = {
    {"Off", "Off", "Off", "Off", "Off", "20", "80", "0"}, {"FSR1", "Off", "Off", "Off", "Off", "20", "80", "0"}, {"FSR1", "Off", "Off", "Off", "Off", "100", "80", "0"},
    {"FSR1", "Off", "Balanced", "Off", "Off", "100", "80", "0"}, {"MAKO", "Off", "Balanced", "Off", "Off", "100", "80", "0"}, {"MAKO", "Off", "Off", "Off", "Off", "100", "10", "0"},
    {"FSR1", "Off", "Fast", "Off", "Off", "0", "10", "0"}, {"Off", "Off", "Off", "Off", "Strong", "20", "80", "0"},
    {"LS1", "Off", "Off", "Off", "Off", "20", "80", "0"}, {"LS1", "Off", "Off", "Off", "Off", "20", "80", "75"}, {"LS1", "Off", "Fast", "Off", "Off", "20", "80", "100"},
    {"Off", "Bicubic", "Off", "Off", "Off", "20", "80", "0"}, {"Off", "Mitchell", "Off", "Off", "Off", "20", "80", "0"}, {"Off", "Lanczos", "Balanced", "Off", "Off", "20", "80", "0"}, {"Off", "Mitchell", "Off", "Off", "Strong", "20", "80", "0"}};
  const Stream one = streams({HEVC10, H264})[0];
  char text[64];
  check(settingsOf->get(settingsOf->self, key[0], text, 64) == -1 && !stateOf(), "no settings without a stream");
  for (const bool smaller : {false, true}) {
    const int from = smaller ? 11 : 0, to = smaller ? 15 : ls1 ? 11 : 8, w = smaller ? 480 : 960, h = smaller ? 270 : 540;
    std::vector<std::vector<float>> fresh;
    std::vector<int> ran;
    Yuv y;
    const auto all = [&](int k) { Set v; for (int i = 0; i < 8; ++i) v.push_back({key[i], set[k][i]}); return v; };
    for (int k = from; k < to; ++k) {
      Session on(one, 640, 360, w, h, all(k));
      if (!y.size) y = coded(art, 4);
      ran.push_back(on.play(y)); fresh.push_back(on.all);
    }
    Session on(one, 640, 360, w, h, all(from));
    on.play(y);
    for (int round = 0; round < 2; ++round) for (int k = from; k < to; ++k) {
      int changed = 0;
      for (int i = 0; i < 8; ++i) { settingsOf->get(settingsOf->self, key[i], text, 64); changed += std::strcmp(text, set[k][i]) != 0; check(settingsOf->set(settingsOf->self, key[i], set[k][i]) == 1, "takes the change"); }
      if (changed) check(api->redraw(on.draws, 0) == 1, "asks for a new picture");
      const int did = on.play(y);
      check(did == ran[size_t(k - from)] && !api->redraw(on.draws, 0) && (did != 1 || on.all == fresh[size_t(k - from)]), "the same picture as a stream that starts that way");
    }
  }
}
static void odd() {
  const Stream one = streams({PYRO, H264})[0];
  {
    Session on(one, 641, 361, 1920, 1080, {{"upscaler", "FSR1"}});
    const Yuv y = coded(split, 1);
    check(on.show(++on.number) == 0, "left to Tsuki when the frame copy is off");
    check(on.play(y) == 1 && std::fabs(g(100, 1000) - .2f) < .02f && std::fabs(g(1800, 1000) - .8f) < .02f, "a stream with an odd size");
    check(on.show(M7FrameMeta{}, false) == 1, "a picture that Tsuki repeats is scaled too"); on.look();
    check(std::fabs(g(1800, 500) - .8f) < .02f, "and is the last one");
    Yuv shortOne = coded(split, 1); shortOne.size -= 2; on.keep(++on.number, shortOne);
    check(on.show(on.number) == 0, "a frame of the wrong size is ignored");
    for (int i = 0; i < 12; ++i) on.keep(++on.number, y); // more than are kept
    check(on.show(on.number) == 1, "the newest frame is there after many that weren't drawn");
    for (int i = 0; i < 12; ++i) check(on.play(y) == 1, "and so are the next ones");
  }
  { Session on(one, 640, 360, 640, 360, {}); check(on.play(coded(flat, 1)) == 0, "nothing to do at the stream's own size"); }
  Session on(one, 1280, 720, 640, 360, {}); check(on.play(coded(flat, 1)) == 0, "or for a smaller window by default");
}

// Run by hand on a device: scaler-pictures-test cost
static void cost() {
  static const struct { const char *name; int w, h, ow, oh; Set set; } all[] = {
    {"FSR1 540p to 800p", 960, 540, 1280, 800, {{"upscaler", "FSR1"}}}, {"FSR1 1080p to 1440p", 1920, 1080, 2560, 1440, {{"upscaler", "FSR1"}}},
    {"FSR1 1440p to 4K", 2560, 1440, 3840, 2160, {{"upscaler", "FSR1"}}}, {"MAKO 1440p to 4K", 2560, 1440, 3840, 2160, {{"upscaler", "MAKO"}}},
    {"LS1 540p to 800p", 960, 540, 1280, 800, {{"upscaler", "LS1"}}}, {"LS1 1080p to 1440p", 1920, 1080, 2560, 1440, {{"upscaler", "LS1"}}}, {"LS1 1440p to 4K", 2560, 1440, 3840, 2160, {{"upscaler", "LS1"}}},
    {"Lanczos 1080p to 800p", 1920, 1080, 1280, 720, {{"downscaler", "Lanczos"}}}, {"Grain 800p", 1280, 800, 1280, 800, {{"grain", "Medium"}}}, {"Nothing to do, 1080p", 1920, 1080, 1920, 1080, {}}};
  std::printf("%-24s %8s %8s %8s   (median ms of 40, %s)\n", "", "copy", "draw", "GPU done", streams({PYRO, H264})[0].name);
  for (const auto &one : all) {
    Session on(streams({PYRO, H264})[0], one.w, one.h, one.ow, one.oh, one.set);
    const Yuv y = coded(ramp, 1);
    std::vector<double> times[3];
    for (int i = 0; i < 45; ++i) {
      const M7FrameMeta m = on.tag(++on.number);
      const double a = testMs(); half->filter(on.copies, y.bytes.get(), y.size, &m);
      const double b = testMs(); on.show(m, false);
      const double c = testMs(); on.screen.finish();
      const double d = testMs();
      if (i >= 5) { times[0].push_back(b - a); times[1].push_back(c - b); times[2].push_back(d - c); }
    }
    for (auto &t : times) std::sort(t.begin(), t.end());
    std::printf("%-24s %8.2f %8.2f %8.2f\n", one.name, times[0][20], times[1][20], times[2][20]);
  }
}

int main(int count, char **arguments) {
  setvbuf(stdout, nullptr, _IONBF, 0);
#ifdef _WIN32
  const HMODULE lib = LoadLibraryA(PLUGIN);
  const auto find = [&](const char *name) { return reinterpret_cast<void *>(GetProcAddress(lib, name)); };
#else
  if (!std::getenv("TSUKI_TEST_VULKAN")) setenv("TSUKI_TEST_OPENGL", "1", 1);
  void *lib = dlopen(PLUGIN, RTLD_NOW);
  if (!lib) std::printf("%s\n", dlerror());
  const auto find = [&](const char *name) { return dlsym(lib, name); };
#endif
  check(lib, "loads");
  if (!lib) return finish("scaler pictures");
  const auto get = reinterpret_cast<const M7MediaV1 *(*)(const char *)>(find("m7_get_provider_v1"));
  half = get("video-filter/1"); api = reinterpret_cast<const M7DrawMediaV1 *>(get("video-draw/1"));
  settingsOf = reinterpret_cast<TsukiGetLiveV1>(find("tsuki_live_v1"))();
  stateOf = reinterpret_cast<uint32_t (*)()>(find("tsuki_scaler_state_v1"));
  check(half && api && !get("audio-output/1"), "both halves, and nothing else");
  M7DrawOpenV1 other{}; other.base.size = sizeof(other); other.backend = 99;
  check(!api->base.open(&other.base), "refuses a graphics API it does not know");
  if (count > 1 && !std::strcmp(arguments[1], "cost")) { cost(); return finish("scaler pictures"); }
  {
    Session on(streams({PYRO, H264})[0], 640, 360, 960, 540, {{"upscaler", "LS1"}});
    ls1 = on.play(coded(flat, 1)) == 1;
    check(((stateOf() & 8) != 0) == ls1, "the menu knows whether there is LS1");
    if (!ls1) std::printf("SKIPPED LS1, since Lossless Scaling isn't here\n");
  }
  colour(); enlarge(); upright(); reduce(); effects(); highRange(); changes(); odd();
  return finish("scaler pictures");
}
