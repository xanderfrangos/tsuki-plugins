// Timestamp Pacing on Linux, made for SteamOS, where Steam's Game Mode runs games
// under X11. As on Windows, it runs in front of core.vrr (see support_provider.h),
// whose stats, graph and latency numbers keep working. Only the time that reaches
// the presenter is replaced.
//
// Tsuki asks for a time with VRR, or with V-Sync and frame pacing. With Timestamp
// Pacing turned off, Tsuki gets core.vrr's answers. Under Wayland this steps aside.
//
// Built with TSUKI_REPLACES (see TSUKI_REPLACEMENTS in the top CMakeLists.txt), it
// goes by core.vrr's name instead, loads the original from Tsuki's package and
// passes everything on to it.
//
// The rules for Gamescope are the fork's. What it learned on a Steam Deck and a
// Steam Machine is in its docs/gamescope-timestamp-pacing-testing.md.
#include <dlfcn.h>
#include <unistd.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include "pacing_provider.h"
#include "provider_settings.h"
#include "support_provider.h"
#ifdef TEST_DISPLAY // the test brings a made-up one
#include TEST_DISPLAY
#else
#include "display_linux.h"
#endif
#ifdef TSUKI_REPLACES
#include "file_settings.h"
#endif
#include "pacer.h"
#include "settings.h"
#include "stream_args.h"

#ifdef TSUKI_REPLACES
// Tsuki also looks these up by name, for its own pacing under Wayland. They jump
// to the original's. One that it doesn't have answers 0, which is no time at all.
#define PASSED_ON(X) X(0, "m7_vrr_playout_v1") X(1, "m7_vrr_playout_v2") X(2, "m7_vrr_playout_v3") X(3, "m7_vrr_playout_v4") \
  X(4, "m7_vrr_playout_v5") X(5, "m7_vrr_playout_v6") X(6, "m7_vrr_playout_v6_smooth") X(7, "m7_vrr_deadline_v1")
extern "C" {
static uint64_t noTime() { return 0; }
#define NO_TIME(n, name) reinterpret_cast<void *>(noTime),
__attribute__((visibility("hidden"), used)) void *timestamp_passed_on[] = {PASSED_ON(NO_TIME)};
}
#define JUMP(n, name) asm(".text\n.globl " name "\n.type " name ", @function\n" name ": jmp *timestamp_passed_on+8*" #n "(%rip)\n");
PASSED_ON(JUMP)
constexpr bool OnByDefault = false; // it is there without anyone choosing it
#else
constexpr bool OnByDefault = true;
#endif

namespace {
constexpr const char *Tag = "[timestamp]";
constexpr uint64_t FurthestUs = 35000; // Tsuki ignores a time more than 40 ms ahead
constexpr uint64_t LeadUs = 1600;      // Tsuki hands a frame over this long before the time it is given
constexpr uint64_t LogEveryUs = 5000000;
constexpr uint64_t GamescopeLatchUs = 4000; // measured by the fork on a Steam Deck

const M7PacingV1 *vrr; // core.vrr
Policy *behind;        // and its session
TimestampStats published;
LiveSettings live{"core.vrr.xanderfrangos.timestamp"};

struct Stream {
  enum Mode { Unknown, Fixed, Limited, Adaptive, Tearing };
  static const char *name(Mode m) {
    const char *const names[] = {"unknown", "a fixed refresh rate", "Steam's frame limit", "VRR", "tearing allowed"};
    return names[m];
  }
  TimestampPacingOptions options;
  Pacer pacer;
  Gamescope gamescope;
  Screen screen;
  Mode mode = Unknown;
  bool inGamescope = false, active = true;
  const bool vsync, vulkan;
  uint32_t settings;
  uint64_t countedFromUs = 0, countedFrom = 0; // refreshes, outside Gamescope
  // The wait before the previous frame was handed over. Tsuki decodes on the same
  // thread, so the next frame can be stuck behind it.
  uint64_t holdFromUs = 0, holdUntilUs = 0;
  uint64_t decodedUs = 0;
  uint64_t logAtUs = 0;

  Stream(int fps, int hz, bool vsync, bool vulkan)
      : options(choose()), pacer(options, fps, 1e6 / std::max(1, hz), true, FurthestUs - LeadUs), vsync(vsync), vulkan(vulkan), settings(live.version()) {
    if (Gamescope::running() && !(inGamescope = gamescope.open()))
      std::fprintf(stderr, "%s Gamescope's settings can't be read\n", Tag);
    // Tsuki doesn't say how long drawing takes here, so this is a guess. PyroWave
    // is also decoded by the graphics card, after Tsuki counts it as decoded.
    pacer.drawUs = vulkan ? 2500 : 1500;
    pacer.hurries = true;
    pacer.reset();
    std::fprintf(stderr, "%s pacing %d FPS by the host's timestamps, V-Sync %s\n", Tag, fps, vsync ? "on" : "off");
  }

  // Gamescope draws its picture some milliseconds before the refresh. A frame
  // that comes later than that has to wait for the next one.
  static TimestampPacingOptions choose() {
    TimestampPacingOptions o = timestampOptions(live);
    if (Gamescope::running()) o.vsyncMarginUs = TimestampPacingOptions::GamescopeVsyncMarginUs;
    return o;
  }
  void reset() { pacer.reset(); countedFromUs = holdFromUs = holdUntilUs = 0; mode = Unknown; }

  void watch(uint64_t nowUs) {
    const Gamescope::State g = inGamescope ? gamescope.read(nowUs) : Gamescope::State();
    const Screen::Refresh r = screen.last(nowUs, g.refreshHz ? g.refreshHz : uint32_t(std::lround(1e6 / pacer.refreshUs)));
    double periodUs = screen.periodUs();
    if (periodUs <= 0) periodUs = g.refreshHz ? 1e6 / g.refreshHz : pacer.refreshUs;
    // VRR comes first: a frame limit then only spaces the frames, and there are
    // no fixed refreshes to line up with. The limit beats tearing.
    const Mode now = !g.valid ? Fixed : g.vrr ? Adaptive : g.limited ? Limited : g.tearing ? Tearing : Fixed;
    // Gamescope shows frames at refreshes even without V-Sync here
    const bool loose = (!vsync && !g.valid) || now == Adaptive || now == Tearing;
    if (now != mode || std::fabs(periodUs - pacer.refreshUs) > 1) {
      mode = now;
      pacer.refreshUs = periodUs;
      pacer.follows = loose;
      pacer.latchUs = g.valid ? GamescopeLatchUs : 0;
      // With V-Sync every frame waits for a refresh of its own. Without it, the
      // newest one wins. Vulkan always gets V-Sync from Gamescope.
      pacer.replaces = g.valid && !vsync && !vulkan && now == Fixed;
      pacer.startGrid();
      countedFromUs = 0;
      published.vrr = now == Adaptive;
      std::fprintf(stderr, "%s %s at %.2f Hz: frames are shown %s\n", Tag, name(mode), 1e6 / periodUs, loose ? "at their own times" : r.valid ? "on the screen's refreshes" : "at their own times, since the refreshes can't be read");
    }
    if (!r.valid || loose) return;
    // Outside Gamescope nothing says whether the screen follows the frames. If
    // it does, it refreshes less often than its settings say.
    if (!g.valid && (!countedFromUs || r.atUs > countedFromUs + 500000)) {
      const double measuredUs = r.number > countedFrom ? double(r.atUs - countedFromUs) / double(r.number - countedFrom) : 0;
      const bool follows = countedFromUs && measuredUs > pacer.refreshUs * 1.02;
      if (follows != pacer.follows) {
        pacer.follows = follows;
        pacer.startGrid();
        std::fprintf(stderr, "%s the screen %s\n", Tag, follows ? "follows the frames (VRR)" : "has a fixed refresh rate");
      }
      countedFromUs = r.atUs; countedFrom = r.number;
    }
    if (!pacer.follows) pacer.grid.observe(r.atUs);
  }

  uint64_t decide(const M7FrameMeta &frame, uint64_t decoded, uint64_t nowUs, uint64_t theirs) {
    if (settings != live.version()) { settings = live.version(); options = choose(); reset(); }
    published.active = active = live.on("pacing", OnByDefault);
    pacer.next = {};
    pacer.next.rtp = m7_generated(&frame) ? 0 : frame.tags[1];
    decodedUs = decoded;
    if (!active) return theirs;
    watch(nowUs);
    log(nowUs);
    const uint64_t from = std::max(frame.reassembled_us, holdFromUs), until = std::min(frame.decode_submit_us, holdUntilUs);
    const uint64_t ours = pacer.plan(frame, decoded, nowUs, frame.reassembled_us && until > from ? until - from : 0);
    if (ours <= nowUs) return nowUs;
    pacer.next.flags |= TS_PLANNED;
    pacer.plannedUs = ours;
    return ours + LeadUs;
  }
  void prepared(uint64_t from, uint64_t until) {
    pacer.next.drawing_us = uint32_t(until > from ? std::min<uint64_t>(until - from, 1000000) : 0);
    holdFromUs = until;
  }
  void commit(uint64_t id, uint64_t submitted) {
    holdUntilUs = submitted;
    if (active) pacer.commit(id);
    TimestampFrame &f = pacer.next;
    f.id = id; f.submitted_us = submitted;
    if (f.flags & TS_PLANNED) f.error_us = int32_t(int64_t(submitted) - int64_t(pacer.plannedUs));
    published.recent[published.count % 64] = f;
    published.queue_us[published.count % 64] = uint32_t(std::min<uint64_t>(submitted > decodedUs + f.drawing_us ? submitted - decodedUs - f.drawing_us : 0, 1000000));
    ++published.count;
  }

  void log(uint64_t nowUs) {
    if (!logAtUs) logAtUs = nowUs + LogEveryUs;
    if (nowUs < logAtUs || !pacer.frames) return;
    logAtUs = nowUs + LogEveryUs;
    std::fprintf(stderr, "%s %.1f FPS source, buffer %.1f ms, late %.1f%%, repeats %u, %s, %s\n", Tag,
                 1e6 / pacer.timing.sourcePeriodUs(), pacer.timing.bufferUs() / 1000, 100. * pacer.late / pacer.frames, pacer.repeats,
                 name(mode), pacer.follows ? "at their own times" : pacer.grid.valid(nowUs) ? "on the refresh grid" : "no refresh grid");
    pacer.frames = pacer.late = pacer.repeats = pacer.missed = 0;
  }
};
// Tsuki has one session at a time. This is ours, in the modes that have one.
std::unique_ptr<Stream> ours;

bool wayland() {
  const auto driver = reinterpret_cast<const char *(*)()>(dlsym(RTLD_DEFAULT, "SDL_GetCurrentVideoDriver"));
  const char *at = driver ? driver() : nullptr;
  return at && !std::strcmp(at, "wayland");
}
Policy *start(int fps, int hz, int adaptive, int scheduled, int vsync, int fixed, const int32_t *settings) {
#ifdef TSUKI_REPLACES
  if (!(behind = vrr->open(fps, hz, adaptive, scheduled, vsync, fixed, settings))) return nullptr;
  live.load(FileSettings(live.table.id).get());
#else
  if (!vrr) return nullptr; // needs core.vrr for everything but the timing
#endif
  published = {};
  published.size = sizeof published;
  published.open = 1; published.vsync = vsync != 0; published.vrr = adaptive != 0;
  // Ultra Low Latency alone picks its own times
  const bool fits = !scheduled && (adaptive || (settings && settings[0]) || (vsync && (fixed & M7_FIXED_PACING)));
  if (wayland()) std::fprintf(stderr, "%s this window uses Wayland, so Tsuki's own pacing is used\n", Tag);
  else if (fits) try { ours = std::make_unique<Stream>(fps, hz, vsync != 0, StreamArgs::read().vulkan); published.possible = 1; }
  catch (...) { ours.reset(); }
  return behind; // so what isn't replaced below can go straight there
}
// Tsuki closes and resets core.vrr itself, unless this has its place
void finish(Policy *) {
  ours.reset();
#ifdef TSUKI_REPLACES
  vrr->close(behind);
#else
  vrr = nullptr;
#endif
  behind = nullptr; published = {}; live.stop();
}
void reset(Policy *) {
#ifdef TSUKI_REPLACES
  vrr->reset(behind);
#endif
  if (ours) ours->reset();
}
uint64_t plan(Policy *, const M7FrameMeta *frame, uint64_t decoded, uint64_t now, int *latched) {
  const uint64_t theirs = vrr->plan(behind, frame, decoded, now, latched);
  return ours ? ours->decide(*frame, decoded, now, theirs) : theirs;
}
uint64_t planWithProposal(Policy *, const M7FrameMeta *frame, uint64_t decoded, uint64_t now, int *latched, const M7TimingProposalV1 *proposal) {
  const uint64_t theirs = m7_pacing_has_proposal(vrr) ? vrr->plan_with_proposal(behind, frame, decoded, now, latched, proposal) : vrr->plan(behind, frame, decoded, now, latched);
  if (!ours) return theirs;
  // FSR Frame Smoothing can move a picture to another moment. Then that is the one to show it at.
  M7FrameMeta moved = *frame;
  if (proposal && proposal->size >= sizeof *proposal && (proposal->flags & M7_TIMING_RECONSTRUCTED)) moved.tags[1] = proposal->intended_rtp;
  return ours->decide(moved, decoded, now, theirs);
}
void prepared(Policy *, uint64_t from, uint64_t until) { vrr->prepared(behind, from, until); if (ours) ours->prepared(from, until); }
void commit(Policy *, uint64_t id, uint64_t submitted, int ok, int latch, uint64_t scheduled) {
  vrr->commit(behind, id, submitted, ok, latch, scheduled);
  if (ours && ok) ours->commit(id, submitted);
}
void snapshot(Policy *, uint64_t now, M7PolicyStats *out, char *text, size_t size) {
  vrr->snapshot(behind, now, out, text, size);
  if (ours && ours->active && text && size)
    std::snprintf(text, size, "Timestamp pacing: %.2f ms buffer, %.1f FPS source\n", ours->pacer.timing.bufferUs() / 1000, 1e6 / ours->pacer.timing.sourcePeriodUs());
}

void replaceTiming(M7PacingV1 &table) {
  table.open = start;
  table.close = finish;
  table.reset = reset;
  table.plan = plan;
  table.prepared = prepared;
  table.commit = commit;
  table.snapshot = snapshot;
}

#ifdef TSUKI_REPLACES
M7ConfigurePacingV1 configureVrr;

// Tsuki's own part, from its package
const M7PacingV1 *original() {
  char self[4096];
  const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
  std::string path(self, n > 0 ? size_t(n) : 0);
  path.erase(path.rfind('/') == std::string::npos ? 0 : path.rfind('/'));
  void *lib = dlopen((path + "/core-plugins/core.vrr.so").c_str(), RTLD_NOW | RTLD_LOCAL);
  const auto get = lib ? reinterpret_cast<M7GetPacingV1>(dlsym(lib, "m7_get_pacing_v1")) : nullptr;
  const M7PacingV1 *table = get ? get() : nullptr;
  if (!m7_pacing_compatible(table)) {
    const char *why = dlerror();
    std::fprintf(stderr, "%s Tsuki's own pacing can't be loaded: %s\n", Tag, why ? why : "it doesn't fit");
    return nullptr;
  }
  configureVrr = reinterpret_cast<M7ConfigurePacingV1>(dlsym(lib, "m7_configure_pacing_v1"));
#define FIND(n, name) if (void *f = dlsym(lib, name)) timestamp_passed_on[n] = f;
  PASSED_ON(FIND)
  return table;
}
#endif
}
TSUKI_LIVE(live)

#ifdef TSUKI_REPLACES
TSUKI_EXPORT const M7PacingV1 *m7_get_pacing_v1() {
  static M7PacingV1 table{};
  static const M7PacingV1 *const chosen = []() -> const M7PacingV1 * {
    if (!(vrr = original())) return nullptr;
    live.load(FileSettings(live.table.id).get());
    if (!live.on("pacing", OnByDefault)) return vrr;
    table.size = uint32_t(std::min<size_t>(vrr->size, sizeof table));
    std::memcpy(&table, vrr, table.size);
    table.size = uint32_t(std::min<size_t>(vrr->size, sizeof table));
    replaceTiming(table);
    if (m7_pacing_has_proposal(vrr)) table.plan_with_proposal = planWithProposal;
    return &table;
  }();
  return chosen;
}
TSUKI_EXPORT int m7_configure_pacing_v1(const M7SettingV1 *settings) {
  m7_get_pacing_v1();
  return configureVrr ? configureVrr(settings) : 0;
}
#else
// Before each stream. Tsuki's own pacing under Wayland has more to it than a time for
// each frame, and only runs in full with nothing in front of it.
TSUKI_EXPORT int32_t m7_support_v1(const char *, const M7SupportedV1 *next, uint32_t count) {
  const M7SupportedV1 *core = m7_supported(next, count, 0);
  if (!core || !core->table || !core->context) return -1;
  if (wayland()) {
    std::fprintf(stderr, "%s this window uses Wayland, so Tsuki's own pacing is used\n", Tag);
    return -1;
  }
  vrr = static_cast<const M7PacingV1 *>(core->table);
  behind = static_cast<Policy *>(core->context);
  return 0;
}
TSUKI_EXPORT int m7_configure_pacing_v1(const M7SettingV1 *settings) { live.load(settings); return 0; }
TSUKI_EXPORT const M7PacingV1 *m7_get_pacing_v1() {
  // What is left out goes straight to core.vrr.
  static M7PacingV1 table{};
  table.version = 1;
  table.size = sizeof table;
  replaceTiming(table);
  table.plan_with_proposal = planWithProposal;
  return &table;
}
#endif
// For the other plugins. Use it on the presenter thread.
TSUKI_EXPORT TimestampStats *tsuki_timestamp_stats_v2() { return &published; }
