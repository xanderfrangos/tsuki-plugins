// Replays recorded streams through Tsuki's own plugin loader, once with core.vrr
// alone and once with Timestamp Pacing in front of it, on a simple model of
// Tsuki's Windows presenter: one thread decodes, draws, waits and presents.
// The scores compare the two on the same recording. They do not predict what a
// real display shows: there is no GPU, compositor or timer jitter here.
//
// Run it from a Tsuki folder, since core.vrr needs the DLLs there:
//   timestamp-replay core.vrr.dll core.vrr.xanderfrangos.timestamp.dll FPS capture.csv [setting=value]...
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "pacing_provider.h"
#include "provider_settings.h"

struct PacingLayer { const char *id, *version; const void *path; const M7SettingV1 *settings; uint32_t next, answers; };
extern "C" {
struct PacingStack;
PacingStack *ml_pacing_load(const PacingLayer *, uint32_t, char *, size_t);
void ml_pacing_free(PacingStack *);
const M7PacingV1 *ml_pacing_table(const PacingStack *);
uint32_t ml_pacing_off(const PacingStack *);
}
struct Frame { uint32_t number, rtp; uint64_t receive, assembled, decode; uint32_t lead; };

static std::vector<Frame> read(const wchar_t *path) {
  std::ifstream in(path);
  std::vector<Frame> out;
  std::map<std::string, size_t> at;
  std::string line;
  uint64_t last = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::vector<std::string> c;
    std::stringstream s(line);
    for (std::string v; std::getline(s, v, ',');) c.push_back(v);
    if (at.empty()) { for (size_t i = 0; i < c.size(); ++i) at[c[i]] = i; continue; }
    const auto get = [&](const char *name) -> uint64_t {
      const auto i = at.find(name);
      return i == at.end() || i->second >= c.size() || c[i->second].empty() ? 0 : std::strtoull(c[i->second].c_str(), nullptr, 10);
    };
    if (c[0] != "decoded" && c[0] != "arrival") continue; // the Windows and the Deck format
    const uint64_t submit = get("decode_submit_us"), done = get("decoder_output_us");
    Frame f{uint32_t(get("frame") + get("frame_number")), uint32_t(get("rtp") + get("rtp_timestamp")),
            get("receive_us"), get("reassembled_us"), 0, uint32_t(get("host_latency_us"))};
    if (!f.assembled || done < submit) continue;
    f.decode = std::min<uint64_t>(done - std::max(submit, std::min(last, done)), 20000);
    last = done;
    // Tsuki's estimate is the host latency plus half the round trip.
    if (f.lead) f.lead += 500;
    out.push_back(f);
  }
  return out;
}

struct Score { double pairs = 0, uneven = 0, wrong = 0, delay = 0, frames = 0, worst = 0, queued = 0; };
static void replay(const M7PacingV1 *api, const std::vector<Frame> &frames, int fps, int hz, bool vsync, double phase, Score &score) {
  // V-Sync off only follows a plugin with VRR on.
  Policy *p = api->open(fps, hz, !vsync, 0, vsync, (vsync ? M7_FIXED_PACING : 0) | M7_ACCEPTS_DXGI_PRESENT_WINDOW | M7_ACCEPTS_CAPTURE_BOUNDS, nullptr);
  if (!p) { std::fprintf(stderr, "a plugin refused the session\n"); std::exit(1); }
  const double refresh = 1e6 / hz;
  const auto vblank = [&](double t) { return std::ceil((t - phase * refresh) / refresh); };
  const auto when = [&](double n) { return (n + phase) * refresh; };
  uint64_t t = 0, id = 0, reported = 0;
  double shownLast = -1, before = 0, beforeThat = 0;
  uint32_t rtp = 0, number = 0;
  int64_t span = 0;
  struct Present { uint64_t id; double n; };
  std::vector<Present> presents;
  for (const Frame &f : frames) {
    const uint64_t start = std::max(t, f.assembled), decoded = start + f.decode;
    M7FrameMeta m{};
    m.tags[0] = f.number; m.tags[1] = f.rtp; m.tags[2] = 1;
    m.receive_us = f.receive; m.reassembled_us = f.assembled; m.decode_submit_us = start; m.modeled_lead_us = f.lead;
    int latch = 1;
    ++id;
    const uint64_t target = api->plan(p, &m, decoded, decoded, &latch), ready = decoded + 500;
    api->prepared(p, decoded, ready);
    uint64_t submitted = ready;
    if (target > ready && target - ready <= 40000) submitted = target;
    else if (target > ready) api->reset(p);
    double shown = double(submitted) + 300;
    uint64_t returns = submitted + 100;
    if (vsync) {
      const double n = std::max(vblank(shown), shownLast + 1); // one refresh each, in order
      score.queued += n > vblank(shown);
      shownLast = n;
      shown = when(n);
      presents.push_back({id, n});
      // The fourth picture has to wait for the first to leave.
      if (presents.size() > 3) returns = std::max(returns, uint64_t(when(presents[presents.size() - 4].n)));
    } else {
      shown = std::max(shown, before + refresh); // no faster than the display
    }
    api->commit(p, id, submitted, 1, 1, 0);
    t = returns;
    if (vsync) {
      const double now = std::floor((double(t) - phase * refresh) / refresh);
      for (size_t i = presents.size(); i-- > 0;)
        if (presents[i].n <= now) {
          if (presents[i].id != reported)
            api->feedback(p, presents[i].id, uint64_t(when(now)), uint32_t(presents[i].n), uint32_t(now), t);
          reported = presents[i].id;
          break;
        }
    }
    // Only frames whose neighbours were captured steadily say something about
    // pacing. A long gap is the host's.
    const int64_t gap = int64_t(int32_t(f.rtp - rtp)) * 100 / 9;
    if (id > 200) {
      const double step = shown - before, prior = before - beforeThat;
      if (f.number == number + 1 && gap > 0 && gap < 25000 && span > 0 && span < 25000) {
        ++score.pairs;
        score.uneven += std::fabs(step - prior) > 2000;
        score.wrong += std::fabs(step - double(gap)) > 2000;
      }
      ++score.frames;
      score.delay += shown - double(f.assembled + f.decode);
      score.worst = std::max(score.worst, shown - double(f.assembled + f.decode));
    }
    span = f.number == number + 1 ? gap : 0;
    beforeThat = before; before = shown; rtp = f.rtp; number = f.number;
  }
  api->close(p);
}

int wmain(int argc, wchar_t **argv) {
  if (argc < 5) { std::fprintf(stderr, "usage: timestamp-replay core.vrr.dll core.vrr.xanderfrangos.timestamp.dll FPS capture.csv [setting=value]...\n"); return 2; }
  const int fps = int(std::wcstol(argv[3], nullptr, 10));
  const auto frames = read(argv[4]);
  if (frames.size() < 1000) { std::fprintf(stderr, "too few frames in the capture\n"); return 1; }
  std::vector<std::string> text;
  for (int i = 5; i < argc; ++i) for (const wchar_t *c = argv[i]; ; ++c) {
    if (c == argv[i] || c[-1] == L'=') text.emplace_back();
    if (!*c) break;
    if (*c != L'=') text.back() += char(*c);
  }
  std::vector<M7SettingV1> settings;
  for (size_t i = 0; i + 1 < text.size(); i += 2) settings.push_back({text[i].c_str(), text[i + 1].c_str()});
  settings.push_back({"vrr_vsync_off", "true"});
  settings.push_back({nullptr, nullptr});
  std::printf("%zu frames at %d FPS\n%-14s %-10s %10s %10s %10s %10s\n", frames.size(), fps, "display", "pacing",
              "uneven", "off source", "delay ms", "worst ms");
  struct { int hz; bool vsync; const char *name; } displays[] = {
    {fps <= 60 ? 60 : 120, true, "V-Sync"}, {144, true, "V-Sync"}, {240, true, "V-Sync"}, {240, false, "VRR"}};
  for (const auto &d : displays) for (int ours = 0; ours < 2; ++ours) {
    PacingLayer layers[2] = {{"core.vrr.xanderfrangos.timestamp", "0.1.0", argv[2], settings.data(), 2, 1}, {"core.vrr", "1.9.7", argv[1], nullptr, 0, 1}};
    char error[256] = "";
    PacingStack *stack = ml_pacing_load(ours ? layers : layers + 1, ours ? 2 : 1, error, sizeof error);
    if (!stack || *error) { std::fprintf(stderr, "%s\n", error); return 1; }
    Score s;
    for (int k = 0; k < (d.vsync ? 8 : 1); ++k) replay(ml_pacing_table(stack), frames, fps, d.hz, d.vsync, k / 8., s);
    if (ml_pacing_off(stack)) { std::fprintf(stderr, "a plugin was turned off\n"); return 1; }
    ml_pacing_free(stack);
    char name[40];
    std::snprintf(name, sizeof name, "%d %s", d.hz, d.name);
    std::printf("%-14s %-10s %9.2f%% %9.2f%% %10.2f %10.1f\n", name, ours ? "timestamp" : "Tsuki", 100 * s.uneven / s.pairs,
                100 * s.wrong / s.pairs, s.delay / s.frames / 1000, s.worst / 1000);
  }
  return 0;
}
