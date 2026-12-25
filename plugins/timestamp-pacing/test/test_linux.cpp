// Plays Tsuki's part on Linux, in made-up time: one thread that decodes, asks for
// a time, waits and hands over, by the rules in Tsuki's smoothing.rs and
// wayland_pacing.rs, in front of a simple Gamescope. It compares Timestamp Pacing
// with handing over every frame at once, which is what Tsuki does under X11.
//   timestamp-linux-test                    the checks
//   timestamp-linux-test FPS capture.csv    scores for a recorded session
#define TEST_DISPLAY "test/fake_display.h"
#include "../linux.cpp"
#include <cstdlib>
#include <random>
#include <sys/stat.h>
#include "capture.h"
#include "check.h"
#define CHECK(what) check(what, "line " LINE(__LINE__) ": " #what)
#define LINE(n) LINE2(n)
#define LINE2(n) #n

static bool replaces = false; // OpenGL without V-Sync: the newest frame wins
struct Result { double uneven = 0, wrong = 0, delayMs = 0, bufferMs = 0; uint64_t furthestUs = 0; int asked = 0, frames = 0, buffers = 0; };
constexpr uint64_t LatchUs = 4000, DrawUs = 900; // Gamescope starts its picture this long before a refresh

static Result play(const std::vector<Frame> &frames, int fps, bool ours, void (*during)(size_t) = nullptr) {
  M7RepairOpenV1 info{};
  info.base.size = sizeof info; info.base.flags = replaces ? 0 : M7_REPAIR_VULKAN_FSR; info.base.fps = uint32_t(fps);
  const M7RepairMediaV1 *part = reinterpret_cast<const M7RepairMediaV1 *>(m7_get_media_v1());
  void *stream = ours ? part->base.open(&info.base) : nullptr;
  if (ours && replaces) static_cast<Stream *>(stream)->vsync = false;
  Result out;
  uint64_t freeUs = 0, handoffUs = 0, holdFromUs = 0, holdUntilUs = 0, previousUs = 0;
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
    // Tsuki rounds the display's rate to whole hertz
    M7VulkanRepairScheduleV1 schedule{};
    schedule.base.decoded_us = nowUs; schedule.base.refresh_us = uint32_t(1000000 / std::lround(1e6 / display.periodUs));
    uint64_t earliest = 0;
    M7AdaptiveRepairFrameV1 r{};
    M7RepairFrameV1 &base = r.base.base.wayland.base;
    base.size = sizeof(M7GpuRepairFrameV1); base.epoch = 1; base.id = i + 1; base.frame = &m; base.previous_target_us = previousUs; base.now_us = nowUs; base.schedule = &schedule.base;
    r.base.gpu_draw_us = i > 2 ? DrawUs : 0; r.base.handoff_us = handoffUs; r.base.earliest_us = &earliest;
    const uint64_t from = std::max(holdFromUs, f.assembled), until = std::min(holdUntilUs, startUs);
    r.base.overlap_us = until > from ? until - from : 0;
    uint32_t phase = 0;
    if (ours) CHECK(part->repair(stream, &base, &phase) == 0);
    CHECK(phase == 0 && schedule.fraction == 0);
    const uint64_t leadUs = std::min<uint64_t>(schedule.base.refresh_us / 5, 1600), wanted = schedule.base.target_us;
    CHECK(!wanted || (wanted > nowUs && wanted - nowUs <= 25000 && schedule.base.source_period_us)); // Tsuki would ignore it
    const uint64_t target = wanted > nowUs && wanted - nowUs <= 25000 ? wanted : 0;
    out.asked += target != 0;
    out.furthestUs = std::max(out.furthestUs, target ? target - nowUs : 0);
    uint64_t submitUs = nowUs + 150;
    if (target && target - leadUs > submitUs) { submitUs = target - leadUs + 60; holdFromUs = nowUs; holdUntilUs = target - leadUs; }
    else holdFromUs = holdUntilUs = 0;
    handoffUs = std::max(submitUs, target);
    previousUs = target;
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
    CHECK(published.count + 1 >= frames.size()); // it learned about every one but the last
    part->base.close(stream);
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
static void settings(const char *text) {
  mkdir("data", 0700); mkdir("data/moonlight-7", 0700); mkdir("data/moonlight-7/xanderfrangos", 0700);
  std::FILE *f = std::fopen("data/moonlight-7/xanderfrangos/settings.json", "wb");
  CHECK(f != nullptr);
  std::fputs(text, f);
  std::fclose(f);
}

int main(int argc, char **argv) {
  char here[2048];
  CHECK(getcwd(here, sizeof here) != nullptr);
  setenv("XDG_DATA_HOME", (std::string(here) + "/data").c_str(), 1);
  settings(R"({"core.vrr.xanderfrangos.timestamp": {"pacing": true, "smoothing": "Light", "target": 990, "min_buffer_ms": 2, "max_buffer_ms": 16, "vsync_margin_us": 2000}})");
  const M7MediaV1 *part = m7_get_media_v1();
  CHECK(!std::strcmp(part->id, "core.video-repair.fsr3") && !std::strcmp(part->contract, "video-repair/1") && part->size == sizeof(M7RepairMediaV1) && part->reset);
  CHECK((part->capabilities & M7_REPAIR_VULKAN_FSR) && !(part->capabilities & M7_REPAIR_DEADLINE_SWAP));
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
    CHECK(ours.furthestUs <= 25000);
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
  play(steady(60, 20, 1500), 60, true, [](size_t i) { if (i == 600) CHECK(tsuki_live_v1()->set(tsuki_live_v1()->self, "max_buffer_ms", "4") == 1); });
  {
    // An older Tsuki sends less. Then there is nothing to answer with
    M7RepairOpenV1 info{};
    info.base.size = sizeof info; info.base.fps = 60;
    void *s = part->open(&info.base);
    M7RepairFrameV1 old{};
    old.size = offsetof(M7RepairFrameV1, schedule);
    uint32_t phase = 0;
    CHECK(reinterpret_cast<const M7RepairMediaV1 *>(part)->repair(s, &old, &phase) == 0);
    part->reset(s);
    part->close(s);
    CHECK(!tsuki_timestamp_stats_v2()->open);
  }
  return finish("Timestamp Pacing on Linux");
}
