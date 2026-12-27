// Plays Tsuki's part on Linux, in made-up time: one thread that decodes, asks for
// a time, waits and hands over, by the rules in Tsuki's x11_pacing.h and
// wayland_pacing.rs, in front of a simple Gamescope. It compares Timestamp Pacing
// with handing over every frame at once, which is what Tsuki does under X11
// without VRR and frame pacing. fake_vrr.cpp is Tsuki's own pacing behind it.
// test_stack.cpp checks the finished plugin in Tsuki's loader.
//   timestamp-linux-test                    the checks
//   timestamp-linux-test FPS capture.csv    scores for a recorded session
#define TEST_DISPLAY "test/fake_display.h"
#include "../linux.cpp"
#include <cstdlib>
#include <random>
#include <sys/stat.h>
#include "capture.h"
#include "check.h"
#include "fake_vrr.h"
#include "streaming/video/ffmpeg-renderers/pacer/vrr/scheduledlead.h"
#define CHECK(what) check(what, "line " LINE(__LINE__) ": " #what)
#define LINE(n) LINE2(n)
#define LINE2(n) #n

static bool replaces = false; // OpenGL without V-Sync: the newest frame wins
struct Result { double uneven = 0, wrong = 0, delayMs = 0, bufferMs = 0; uint64_t furthestUs = 0; int asked = 0, frames = 0, buffers = 0; };
constexpr uint64_t LatchUs = 4000, DrawUs = 900; // Gamescope starts its picture this long before a refresh

static int32_t always[6] = {1, 1000, 9950, 120, 500, 1}, never[6] = {}; // Tsuki's VRR settings

// Tsuki opens its own pacing first and hands it over. It isn't there to hand over when ours has its place.
static const M7PacingV1 *core;
#ifndef TSUKI_REPLACES
static Policy *session;
#endif
static Policy *openBoth(const M7PacingV1 *part, int fps, int hz, int adaptive, int vsync, int fixed, const int32_t *vrrSettings) {
#ifndef TSUKI_REPLACES
  static const M7SettingV1 chosen[] = {{"pacing", "true"}, {"smoothing", "Light"}, {nullptr, nullptr}};
  CHECK(m7_configure_pacing_v1(chosen) == 0);
  session = core->open(fps, hz, adaptive, 0, vsync, fixed, vrrSettings);
  const M7SupportedV1 next{sizeof next, "core.vrr", "video-pacing/1", "1.9.7", core, session};
  CHECK(m7_support_v1(next.contract, &next, 1) == 0);
#endif
  return part->open(fps, hz, adaptive, 0, vsync, fixed, vrrSettings);
}
static void closeBoth(const M7PacingV1 *part, Policy *p) {
  part->close(p);
#ifndef TSUKI_REPLACES
  core->close(session);
#endif
}
static Policy *begin(const M7PacingV1 *part, int fps) {
  // As Tsuki does it: VRR when it is on there, and otherwise V-Sync with frame pacing. The rate is in whole hertz.
  const int hz = int(std::lround(1e6 / display.periodUs));
  const bool vrr = display.vrr || replaces;
  return openBoth(part, fps, hz, vrr && fps < hz, !replaces, vrr ? 0 : M7_FIXED_PACING, vrr ? always : never);
}

static Result play(const std::vector<Frame> &frames, int fps, bool ours, void (*during)(size_t) = nullptr) {
  const M7PacingV1 *part = m7_get_pacing_v1();
  Policy *stream = ours ? begin(part, fps) : nullptr;
  Result out;
  uint64_t freeUs = 0;
  double shownLast = -1, before = 0, prior = 0, period = display.periodUs;
  int64_t spanBefore = 0;
  uint32_t rtp = 0, number = 0;
  int pairs = 0, scored = 0;
  std::vector<double> waiting;
  for (size_t i = 0; i < frames.size(); ++i) {
    if (during) during(i);
    const Frame &f = frames[i];
    const uint64_t startUs = std::max(freeUs, f.assembled), nowUs = startUs + f.decode;
    M7FrameMeta m{};
    m.tags[0] = f.number; m.tags[1] = f.rtp; m.tags[2] = 1;
    m.receive_us = f.receive; m.reassembled_us = f.assembled; m.decode_submit_us = startUs; m.modeled_lead_us = f.lead;
    int latched = 0;
    const uint64_t wanted = ours ? part->plan(stream, &m, nowUs, nowUs, &latched) : 0;
    if (ours) part->prepared(stream, nowUs, nowUs);
    CHECK(wanted <= nowUs + M7_VRR_QUEUE_HORIZON_US); // Tsuki would ignore it
    const uint64_t leadUs = 1600, target = wanted > nowUs ? wanted : 0;
    out.asked += target != 0;
    out.furthestUs = std::max(out.furthestUs, target ? target - nowUs : 0);
    uint64_t submitUs = nowUs + 150;
    if (target && target - leadUs > submitUs) submitUs = target - leadUs + 60;
    if (ours) part->commit(stream, i + 1, submitUs, 1, latched, std::max(submitUs, target));
    const double readyUs = double(std::max(submitUs, nowUs + DrawUs));
    double shown;
    if (display.vrr || display.tearing) shown = std::max(readyUs + 1500, before + (display.vrr ? display.periodUs : 0));
    else {
      // FIFO: each frame gets a refresh, in order, if it is there before the cutoff
      if (display.periodUs != period) { shownLast = std::floor((before - display.phaseUs) / display.periodUs); period = display.periodUs; }
      const double n = std::max(std::ceil((readyUs + LatchUs - display.phaseUs) / display.periodUs), shownLast + !replaces);
      shownLast = n;
      shown = n * display.periodUs + display.phaseUs;
    }
    display.lastShownUs = uint64_t(shown); ++display.shownCount;
    waiting.push_back(shown);
    freeUs = submitUs + 100;
    // Three pictures at most: the next has to wait for the first to be shown
    if (waiting.size() > 3) freeUs = std::max(freeUs, uint64_t(waiting[waiting.size() - 4]));
    const int64_t gap = int64_t(int32_t(f.rtp - rtp)) * 100 / 9;
    if (i > frames.size() / 4) {
      const double step = shown - before;
      if (f.number == number + 1 && gap > 0 && gap < 60000 && spanBefore > 0 && spanBefore < 60000) {
        ++pairs;
        out.uneven += std::fabs(step - prior) > 2000;
        out.wrong += std::fabs(step - double(gap)) > 2000;
      }
      out.delayMs += (shown - double(f.assembled + f.decode)) / 1000;
      ++scored;
    }
    spanBefore = f.number == number + 1 ? gap : 0;
    prior = shown - before; before = shown; rtp = f.rtp; number = f.number;
  }
  if (ours) {
    for (const auto &f : published.recent) if (f.flags & TS_PACED) { out.bufferMs += f.buffer_us / 1000.; ++out.buffers; }
    CHECK(published.count == frames.size());
    closeBoth(part, stream);
  }
  out.frames = int(frames.size());
  out.uneven *= 100. / std::max(1, pairs); out.wrong *= 100. / std::max(1, pairs); out.delayMs /= std::max(1, scored); out.bufferMs /= std::max(1, out.buffers);
  return out;
}

static std::vector<Frame> steady(int fps, int seconds, double jitterUs, double spikes = 0.004) {
  std::mt19937 random(7);
  std::gamma_distribution<double> late(1.5, jitterUs / 1.5);
  std::uniform_real_distribution<double> chance(0, 1);
  std::vector<Frame> out;
  uint64_t last = 0;
  for (int i = 0; i < fps * seconds; ++i) {
    const double captured = 1000000 + i * 1e6 / fps;
    const uint64_t received = std::max(last + 50, uint64_t(captured + 4000 + late(random) + (chance(random) < spikes ? 9000 : 0)));
    last = received;
    out.push_back({uint32_t(i + 1), uint32_t(std::llround(captured * 0.09)), received, received + 300, 1800 + uint64_t(chance(random) * 400), 4000});
  }
  return out;
}
#ifdef TSUKI_REPLACES
static void settings(const char *text) {
  mkdir("data", 0700); mkdir("data/moonlight-7", 0700); mkdir("data/moonlight-7/xanderfrangos", 0700);
  std::FILE *f = std::fopen("data/moonlight-7/xanderfrangos/settings.json", "wb");
  CHECK(f != nullptr);
  std::fputs(text, f);
  std::fclose(f);
}
#endif

int main(int argc, char **argv) {
  char here[2048];
  CHECK(getcwd(here, sizeof here) != nullptr);
  setenv("XDG_DATA_HOME", (std::string(here) + "/data").c_str(), 1);
#ifdef TSUKI_REPLACES
  settings(R"({"core.vrr.xanderfrangos.timestamp": {"pacing": true, "smoothing": "Light"}})");
  const M7PacingV1 *part = m7_get_pacing_v1();
  CHECK(part && m7_pacing_compatible(part) && part != vrr);
  if (!part) return finish("Timestamp Pacing on Linux");
  void *lib = dlopen("core.vrr.so", RTLD_NOW | RTLD_NOLOAD);
  core = vrr;
#else
  const M7PacingV1 *part = m7_get_pacing_v1();
  void *lib = dlopen((std::string(here) + "/core-plugins/core.vrr.so").c_str(), RTLD_NOW);
  const auto get = lib ? reinterpret_cast<M7GetPacingV1>(dlsym(lib, "m7_get_pacing_v1")) : nullptr;
  core = get ? get() : nullptr;
#endif
  const auto theirs = lib ? reinterpret_cast<FakeVrr *(*)()>(dlsym(lib, "fake_vrr")) : nullptr;
  CHECK(theirs != nullptr);
  if (!theirs) return finish("Timestamp Pacing on Linux");
  FakeVrr &behind = *theirs();
  const auto compare = [](const char *what, const std::vector<Frame> &frames, int fps) {
    const Result plain = play(frames, fps, false), ours = play(frames, fps, true);
    std::printf("%-34s uneven %6.2f%% -> %5.2f%%   off source %6.2f%% -> %5.2f%%   delay %5.1f -> %5.1f ms\n", what, plain.uneven, ours.uneven, plain.wrong, ours.wrong, plain.delayMs, ours.delayMs);
    std::fflush(stdout);
    return std::make_pair(plain, ours);
  };
  const auto screen = [](double hz, bool vrr = false, bool limited = false, bool tearing = false) { display = {}; display.periodUs = 1e6 / hz; display.vrr = vrr; display.limited = limited; display.tearing = tearing; display.phaseUs = 1234; };
  if (argc > 2) {
    const int fps = std::atoi(argv[1]);
    const auto frames = read(argv[2]);
    CHECK(frames.size() > 1000);
    for (const double hz : {60., 90., 120.}) if (hz + 1 >= fps) { screen(hz); compare((std::to_string(int(hz)) + " Hz").c_str(), frames, fps); }
    screen(120, true); compare("120 Hz, VRR", frames, fps);
    return 0;
  }

  // The refresh grid: a rate that fits the screen comes out even
  for (const auto &[fps, hz] : {std::pair<int, double>{60, 120.008}, {60, 59.94}, {90, 90}, {120, 120.008}, {30, 90}}) {
    screen(hz);
    char what[64];
    std::snprintf(what, sizeof what, "%d FPS at %.2f Hz", fps, hz);
    const auto [plain, ours] = compare(what, steady(fps, 60, 1500), fps);
    CHECK(ours.uneven <= plain.uneven * 0.8 + 0.2); // see the README for what fixed rates can and can't do here
    CHECK(ours.furthestUs <= FurthestUs);
    // At the screen's own rate a queue builds up either way, and there is nothing to hold
    if (hz > fps * 1.2) CHECK(ours.asked > ours.frames / 2); else CHECK(ours.delayMs < plain.delayMs + 0.1);
    CHECK(ours.delayMs < plain.delayMs + 1e3 / hz + 8);
    CHECK(ours.bufferMs < 14); // our own waiting doesn't make the buffer grow
  }
  replaces = true;
  screen(90);
  { const auto [plain, ours] = compare("90 FPS at 90 Hz, no V-Sync", steady(90, 60, 1500), 90); CHECK(ours.uneven < plain.uneven); }
  replaces = false;
  // Steam's frame limit, and VRR and tearing without a grid
  screen(90, false, true);
  CHECK(compare("90 FPS at 90 Hz, frame limit on", steady(90, 60, 1500), 90).second.uneven < 1.5);
  screen(120, true);
  { const auto [plain, ours] = compare("90 FPS, VRR", steady(90, 60, 1500), 90); CHECK(ours.uneven < 1.5 && ours.uneven < plain.uneven / 4); }
  screen(120, true, true);
  CHECK(compare("90 FPS, VRR and frame limit", steady(90, 60, 1500), 90).second.uneven < 1.5);
  screen(120, false, false, true);
  CHECK(compare("90 FPS, tearing allowed", steady(90, 60, 1500), 90).second.uneven < 1.5);
  // Nothing can be read: still at the frames' own times, never held for a grid
  screen(120); display.readable = false;
  CHECK(compare("60 FPS, refreshes unknown", steady(60, 40, 1500), 60).second.asked > 1000);
  // Outside Gamescope the screen may follow the frames without anything saying so
  screen(120, true); display.gamescope = false;
  { const Result r = play(steady(90, 40, 1500), 90, true); CHECK(r.uneven < 3); }
  // Quick access: VRR off, another refresh rate, VRR on again, all during one stream
  screen(120, true);
  {
    const Result r = play(steady(60, 80, 1500), 60, true, [](size_t i) {
      if (i == 1200) { display.vrr = false; }
      if (i == 2400) { display.periodUs = 1e6 / 60.; }
      if (i == 3600) { display.periodUs = 1e6 / 120.; display.vrr = true; }
    });
    std::printf("switching during a stream          uneven %.2f%%, delay %.1f ms\n", r.uneven, r.delayMs);
    CHECK(r.uneven < 2);
  }
  // Settings that change during a stream, as the menu will do one day
  screen(120, true);
  play(steady(60, 20, 1500), 60, true, [](size_t i) { if (i == 600) CHECK(tsuki_live_v1()->set(tsuki_live_v1()->self, "smoothing", "Standard") == 1); });
  {
    // Tsuki's own pacing takes part in everything, and only its time is replaced
    screen(120, true);
    behind = {};
#ifdef TSUKI_REPLACES
    CHECK(m7_configure_pacing_v1(nullptr) == 0 && behind.configured == 1);
#endif
    Policy *p = begin(part, 60);
    CHECK(behind.open == 1 && published.open && published.possible);
    M7FrameMeta m{};
    int latched = 0;
    M7TimingProposalV1 moved{sizeof moved, M7_TIMING_RECONSTRUCTED, 0, 0, 0};
    uint64_t now = 5000000, ahead = 0;
    for (uint32_t i = 1; i <= 200; ++i) {
      now += 16667;
      m.tags[0] = i; m.tags[1] = i * 1500; m.tags[2] = 1; m.receive_us = now - 3000; m.reassembled_us = now - 2500; m.decode_submit_us = now - 2000; m.modeled_lead_us = 4000;
      moved.intended_rtp = m.tags[1];
      const uint64_t at = i % 2 ? part->plan(p, &m, now, now, &latched) : part->plan_with_proposal(p, &m, now, now, &latched, &moved);
      ahead += at != now + 1000;
      part->prepared(p, now, now + 300);
      part->commit(p, i, std::max(at - LeadUs, now + 300), 1, latched, at);
    }
    CHECK(ahead > 190 && behind.planned == 200 && behind.proposed == 100 && behind.prepared == 200 && behind.committed == 200);
    CHECK(behind.scheduledUs > now && behind.submittedUs == behind.scheduledUs - LeadUs);
    CHECK(published.recent[(published.count - 1) % 64].drawing_us == 300);
    part->commit(p, 201, now, 0, 0, now); // not shown
    CHECK(behind.committed == 201 && published.count == 200);
    M7PolicyStats stats{};
    char text[128] = "";
    part->snapshot(p, now, &stats, text, sizeof text);
    CHECK(!std::strncmp(text, "Timestamp pacing:", 17));
    part->reset(p);
#ifdef TSUKI_REPLACES
    CHECK(part->points(p, now, nullptr, 0) == 7 && behind.reset == 1);
#else
    CHECK(!part->points && behind.reset == 0); // Tsuki goes straight there
#endif
    // Turned off from the menu, Tsuki's own times count
    CHECK(tsuki_live_v1()->set(tsuki_live_v1()->self, "pacing", "false") == 1);
    CHECK(part->plan(p, &m, now, now, &latched) == now + 1000 && !published.active);
    part->snapshot(p, now, &stats, text, sizeof text);
    CHECK(!std::strcmp(text, "theirs"));
    closeBoth(part, p);
    CHECK(behind.open == 0 && !published.open && !ours);
    // With Ultra Low Latency alone it stays out of the way
    p = openBoth(part, 60, 120, 0, 1, 0, never);
    CHECK(published.open && !published.possible && part->plan(p, &m, now, now, &latched) == now + 1000);
    closeBoth(part, p);
#ifdef TSUKI_REPLACES
    // Tsuki finds these by name in this library
    const auto find = [](const char *name) { return dlsym(RTLD_DEFAULT, name); };
    const auto playout = reinterpret_cast<uint64_t (*)(uint64_t, uint64_t, uint64_t)>(find("m7_vrr_playout_v1"));
    const auto deadline = reinterpret_cast<uint64_t (*)(uint64_t)>(find("m7_vrr_deadline_v1")), missing = reinterpret_cast<uint64_t (*)(uint64_t)>(find("m7_vrr_playout_v4"));
    CHECK(playout && playout(1, 2, 3) == 123 && deadline && deadline(4) == 5 && missing && missing(9) == 0);
#endif
  }
  return finish("Timestamp Pacing on Linux");
}
