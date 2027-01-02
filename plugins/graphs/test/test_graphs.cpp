// Fixed input to numbers and to pictures, then the finished plugin on a
// screen like Tsuki's. Pictures go to build/pictures for a person to look at.
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include "card.h"
#include "check.h"
#include "live.h"
#include "provider_extensions.h"
#include "save_png.h"
#include "scene.h"
#include "test_screen.h"
#include "viewer.h"

static bool about(float a, float b, float within = 0.01f) { return std::fabs(a - b) <= within; }

// The capture latency, under the name that Tsuki's stats have for it
static void capture() {
  std::unique_ptr<Feed> feed(new Feed);
  Feed &f = *feed;
  auto run = [&](bool vsync, bool vrr, uint32_t kind, uint32_t from, uint64_t at) { // twenty frames, each captured 8 ms before it is drawn
    f.mode(vsync, vrr, {});
    for (uint32_t i = from; i < from + 20; ++i, at += 8000) {
      StreamingFrameMeta m{}; m.tags[0] = i; m.tags[1] = i * 720; m.receive_us = m.reassembled_us = at - 2000; m.modeled_lead_us = 6000;
      f.drawing(i, m, at, nullptr);
      f.presentation({i, at + 1000, at + 1500, STREAMING_PRESENT_CALL, 0, 0, 0, 0, 0});
      if (kind) f.presentation({i, at + 5000, at + 5100, kind, 0, 0, 0, i, i});
    }
    return f.take(0.1);
  };
  auto is = [](const Point &p, CaptureEnd end, float ms) { const Value &v = p.main[CaptureToDisplay]; return p.end == end && (ms ? v.has && about(v.mean, ms) : !v.has); };
  auto named = [](const Point &p, const wchar_t *name) { for (const GraphSpec &g : GRAPHS) if (g.id == CaptureToDisplay) return !std::wcscmp(graphName(g, p.end), name); return false; };
  Point p;
  f.start(); p = f.take(0.1);
  check(is(p, CaptureEnd::Present, 0) && named(p, L"Capture-to-Present"), "nothing measured yet");
  p = run(false, true, 0, 1, 1000000);
  check(is(p, CaptureEnd::Submit, 9) && named(p, L"Capture-to-Submit"), "without a display time it ends when the frame is handed over");
  p = run(false, true, STREAMING_REFRESH, 21, 2000000);
  check(p.end == CaptureEnd::Present && about(p.main[CaptureToDisplay].high, 13), "with a refresh it ends there");
  p = run(false, true, STREAMING_DISPLAY, 41, 3000000);
  check(is(p, CaptureEnd::Render, 13) && named(p, L"Capture-to-Render"), "with a display time it ends there");
  p = run(false, true, 0, 61, 4000000);
  check(p.end == CaptureEnd::Render, "a second without display times changes nothing");
  p = run(false, true, 0, 81, 6000000);
  check(is(p, CaptureEnd::Submit, 9), "two seconds do");
  f.stop();
  f.start();
  p = run(true, false, 0, 1, 1000000);
  check(is(p, CaptureEnd::Waiting, 0) && named(p, L"Capture-to-Display"), "with V-Sync at a fixed rate it waits for a refresh");
  p = run(true, false, STREAMING_REFRESH, 21, 2000000);
  check(is(p, CaptureEnd::Present, 13), "and shows that");
  p = run(true, false, 0, 41, 6000000);
  check(is(p, CaptureEnd::Waiting, 0), "and waits again once there are none");
  f.stop();
  // Host pacing covers Tsuki's VRR history, or 20 seconds without VRR
  auto uneven = [&](bool vrr, int seconds) { // one uneven frame, then 60 even seconds at 125 FPS
    f.mode(false, vrr, {0, 0, seconds, 500});
    f.start();
    uint32_t rtp = 0;
    for (uint32_t i = 1; i < 7600; ++i) { rtp += i == 50 ? 1440 : 720; f.arrival({i, rtp, 0, 0, 0, 0, 0, i * 8000ull}); }
    p = f.take(0.1); f.stop();
    return p.main[IncomingSmoothness].mean;
  };
  check(uneven(false, 120) == 100 && uneven(true, 120) < 100 && uneven(true, 30) == 100, "host pacing forgets as fast as Tsuki's");
}

static void numbers() {
  std::unique_ptr<Feed> feed(new Feed);
  Feed &f = *feed;
  f.start();
  f.counters({});
  f.take(0.1);
  // Ten frames, 8 ms apart but for one 20 ms late, with 1000 bytes each
  uint64_t at = 1000000;
  auto meta = [](uint32_t n, uint64_t us) { StreamingFrameMeta m{}; m.tags[0] = n; m.tags[1] = n * 720; m.tags[2] = 1; m.receive_us = us - 1500; m.reassembled_us = us; m.decode_submit_us = us; m.modeled_lead_us = 6000 + 4200; return m; };
  for (uint32_t i = 1; i <= 10; ++i) {
    at += i == 6 ? 28000 : 8000;
    f.arrival({i, i * 720, 1000, 0, 12, 3, at - 1500, at});
    f.decode({i, i * 720, at, at + 2500});
    f.drawing(i, meta(i, at), at + 3000, nullptr);
    f.presentation({i, at + 4000, at + 4300, STREAMING_PRESENT_CALL, 0, 0, 0, 0, 0});
    f.presentation({i, at + 4300, 0, STREAMING_SUBMISSION, i, i * 720, 1, 0, 0});
    f.presentation({i, at + 9000, at + 9100, STREAMING_DISPLAY, 0, 0, 0, 0, 0});
  }
  StreamingCountersV1 c{};
  c.wire_bytes = 125000; c.queue_depth = 2; c.frames_lost = 1; c.skipped = 2; c.queue_drops = 1;
  f.counters(c);
  Point p = f.take(0.1);
  auto is = [&](GraphId id, float mean, float within = 0.01f) { return p.main[id].has && about(p.main[id].mean, mean, within); };
  check(is(IncomingFrametime, 92 / 9.0f) && about(p.main[IncomingFrametime].low, 8) && about(p.main[IncomingFrametime].high, 28), "frame times, with the late frame kept visible");
  check(is(Bandwidth, 10) && about(p.second[Bandwidth], 0.8f), "bandwidth in Mbps");
  check(is(NetworkLatency, 12) && is(NetworkJitter, 3) && is(DecodingTime, 2.5f) && is(Reassembly, 1.5f), "latency, jitter, decoding and reassembly time");
  check(is(NetworkDrops, 1) && is(QueueDepth, 2), "lost and queued frames");
  check(is(ClientDrops, 0), "frames skipped before decoding are not dropped by pacing");
  check(is(FrameQueue, 1.5f), "the wait after decoding, up to the scheduled handover");
  check(is(HostLatency, 4.2f), "the host's processing latency, without the network's part");
  check(is(RenderingFrametime, 92 / 9.0f) && is(RenderingTime, 0.3f), "time between pictures, and to hand one over");
  check(is(CaptureToDisplay, 10.2f + 1.5f + 9) && p.estimated && p.end == CaptureEnd::Render, "capture to when it was shown, marked as an estimate");
  check(about(p.main[PresentedSmoothness].high, 20) && about(p.second[PresentedSmoothness], 0), "uneven pictures from an even host");
  check(p.main[IncomingSmoothness].has && about(p.main[IncomingSmoothness].mean, 100), "the host's smoothness score");
  check(!p.main[AudioBuffer].has && !p.main[AudioTrouble].has, "nothing is made up for plugins that aren't there");
  p = f.take(0.1);
  check(is(IncomingFrametime, 100) && is(DecodingTime, 2.5f) && is(Bandwidth, 0) && is(NetworkDrops, 0), "a pause shows as a slow frame, and times keep their last value");
  f.sound({0, 1, 48000, 4}); f.sound({480, 2, 48000, 4}); f.sound({960, 3, 48000, 6}); f.sound({0, 4, 0, 9});
  p = f.take(0.1);
  check(is(AudioTrouble, 2) && p.second[AudioTrouble] < 0 && !p.main[AudioBuffer].has, "interruptions Tsuki reports, without the Audio Buffer's numbers");
  check((p = f.take(0.1), is(AudioTrouble, 0)), "and once");
  f.gap();
  f.arrival({20, 14400, 1000, 0, 12, 3, 0, at + 900000});
  p = f.take(0.1);
  check(is(IncomingFrametime, 100), "missing reports are not a slow frame");
  f.stop();

  // Frames that pacing drops: 3 is replaced by 4, 6 isn't accepted, and only the
  // report about 8 got lost
  f.start();
  f.counters({});
  for (uint32_t i = 1; i <= 9; ++i) {
    f.decode({i, i * 720, at, at + i});
    if (i == 3) continue;
    f.drawing(i, meta(i, at + i * 8000), at + i * 8000, nullptr);
    if (i != 8) f.presentation({i, 0, 0, STREAMING_SUBMISSION, i, i * 720, i != 6, 0, 0});
  }
  f.counters({});
  check((p = f.take(0.1), is(ClientDrops, 2)), "a replaced and a refused frame were dropped by pacing");
  f.counters({});
  check((p = f.take(0.1), is(ClientDrops, 0)), "and count once");
  f.stop();
  capture();

  // Tsuki's demo clip has no session, only pictures and the pacing plugin
  std::unique_ptr<TimestampStats> s(new TimestampStats{});
  s->open = s->active = 1; s->size = sizeof(TimestampStats);
  for (uint32_t i = 1; i < 30; ++i) {
    const uint64_t us = 9000000 + i * 16667;
    StreamingFrameMeta m = meta(i, us); m.tags[1] = i * 1500; m.modeled_lead_us = 0;
    f.drawing(i, m, us, s.get()); f.drawing(i, m, us, s.get());
    TimestampFrame t{}; t.id = i; t.submitted_us = us + 5000; t.rtp = m.tags[1]; t.drawing_us = 900;
    s->queue_us[s->count % 64] = 700;
    s->recent[s->count++ % 64] = t;
  }
  p = f.take(0.1);
  check(is(IncomingFrametime, 16.667f) && is(RenderingFrametime, 16.667f) && is(RenderingTime, 0.9f) && is(FrameQueue, 0.7f), "a clip without a stream, once per picture");

  AudioStatsMap writer;
  check(writer.open(AudioStatsMap::self(), true) && f.audio.open(AudioStatsMap::self(), false), "sound numbers are shared between processes");
  if (writer.stats && f.audio.stats) {
    writer.stats->target_ms = 30; writer.stats->underruns = 2; writer.stats->refused = 1;
    for (int i = 0; i < 5; ++i) writer.stats->add({i ? 10.0f : 0, 10, 25.0f + float(i)});
    p = f.take(0.1);
    check(is(AudioBuffer, 27) && about(p.second[AudioBuffer], 30) && is(AudioTrouble, 3) && about(p.second[AudioTrouble], 2), "sound buffer and gaps");
    p = f.take(0.1);
    check(is(AudioTrouble, 0), "a gap counts once");
    const auto gaps = [&](uint32_t u, uint32_t r) { writer.stats->underruns = u; writer.stats->refused = r; p = f.take(0.1); return p.main[AudioTrouble].mean; };
    check(gaps(12, 4) == 13, "only what is new");
    check(gaps(0, 0) == 0 && gaps(1, 0) == 1, "no spike when the sound starts over, and then only new gaps");
    check(gaps(9, 2) == 10 && gaps(2, 3) == 3, "also if it was never seen at 0");
    gaps(12, 4); writer.stats->add({10, 10, 99}); // and then another stream, while the numbers are still those of the last one
    f.start(); p = f.take(0.1); check(is(AudioTrouble, 0) && !p.main[AudioBuffer].has, "a new stream starts with nothing");
    check(gaps(0, 0) == 0 && gaps(1, 0) == 1, "and counts what happens in it");
    writer.stats->add({10, 10, 21}); p = f.take(0.1); check(is(AudioBuffer, 21) && is(AudioTrouble, 0), "the buffer too");
    gaps(12, 4); f.start(); check(gaps(1, 0) == 1, "if the sound is there before the first look");
    f.stop(); f.stop(); p = f.take(0.1); check(is(AudioTrouble, 0), "ending it twice changes nothing");
    writer.stats->count = 2; writer.stats->recent[0].buffered_ms = 30; writer.stats->recent[1].buffered_ms = 32; p = f.take(0.1); check(is(AudioBuffer, 31), "only the two there are");
  }
}

// What Tsuki passes on in its sandbox, some frames later
static void passedOn() {
  std::unique_ptr<Feed> feed(new Feed);
  Feed &f = *feed;
  f.start();
  check(!f.told().known, "nothing is known about the mode at first");
  f.tell(Json::parse(R"({"version":1,"profile":{"kbps":0,"vsync":true,"vrr":false},"visible":true,"revision":3})"));
  check(f.told().known && f.told().vsync && !f.told().vrr && !f.told().timestamp, "what the stream was started with");
  uint64_t at = 1000000;
  for (uint32_t i = 1; i <= 60; ++i, at += 8000) {
    StreamingFrameMeta m{}; m.tags[0] = i; m.tags[1] = i * 720; m.reassembled_us = at - 1000;
    f.drawing(i, m, at, nullptr);
    f.presentation({i, at + 2000, at + 2300, STREAMING_PRESENT_CALL, 0, 0, 0, 0, 0});
    if (i == 25) f.take(0.1); // pictures from before it said anything don't have its part
    if (i <= 10) continue;
    const std::string s = "{\"version\":1,\"pacing\":[{\"id\":" + std::to_string(i - 10) + ",\"submitted_us\":" + std::to_string(at - 78000) + ",\"rtp\":1,\"flags\":" +
      std::to_string(STREAMING_DETAIL_ACTIVE | STREAMING_DETAIL_VRR | STREAMING_DETAIL_QUEUE) + ",\"queue_us\":700,\"drawing_us\":900,\"error_us\":-5}]}";
    f.tell(Json::parse(s));
  }
  Point p = f.take(0.1);
  auto is = [&](GraphId id, float mean) { return p.main[id].has && about(p.main[id].mean, mean); };
  check(is(RenderingTime, 1.2f) && is(FrameQueue, 0.7f) && is(RenderingFrametime, 8) && about(p.main[RenderingFrametime].high, 8), "the pacing plugin's part joins the picture it is about");
  check(f.told().timestamp && f.told().vrr && !f.told().vsync, "and tells the mode in use");
  f.tell(Json::parse(R"({"version":1,"audio":[{"sequence":1,"buffered_us":25000,"target_us":30000,"interval_us":0,"request_us":10000,"underruns":4,"refused":1},
    {"sequence":2,"buffered_us":27000,"target_us":30000,"interval_us":10000,"request_us":10000,"underruns":6,"refused":2}]})"));
  p = f.take(0.1);
  check(is(AudioBuffer, 26) && about(p.second[AudioBuffer], 30) && is(AudioTrouble, 3) && about(p.second[AudioTrouble], 2), "the sound buffer, and only new gaps");
  f.stop();

  Viewer v; v.asks = true;
  StreamingProposalV1 q{}; uint8_t out[1024];
  auto asked = [&](uint64_t now) { return v.poll(now, &q, out, sizeof out) == STREAMING_HOOK_VIEWER ? std::string(reinterpret_cast<char *>(out), q.length) : std::string(); };
  auto answer = [&](bool yes, const char *s) { return bool(v.result(q.tag, yes, reinterpret_cast<const uint8_t *>(s), std::strlen(s))); };
  check(!v.ask("{\"op\":\"end\"}"), "not before the user agreed");
  check(asked(1) == "{\"op\":\"snapshot\"}" && asked(50000).empty() && !answer(false, "") && !v.allowed, "asks once, and nothing before the user agreed");
  check(asked(1000000).empty() && !asked(2100000).empty() && answer(true, "{\"version\":1,\"revision\":18446744073709551615,\"visible\":true}") && v.allowed && v.visible, "tries again a little later");
  v.toggleStats();
  check(v.ask("{\"op\":\"end\"}") && !v.ask("{\"op\":\"disconnect\"}"), "one thing at a time");
  check(asked(2200000) == "{\"op\":\"visibility\",\"revision\":18446744073709551615,\"visible\":false}" && answer(true, "{\"version\":1,\"revision\":4,\"visible\":false}") && !v.visible, "switches the stats it last saw");
  check(asked(2250000) == "{\"op\":\"end\"}" && asked(3000000).empty() && v.busy() && !answer(true, "{}") && v.allowed, "waits for the user's answer");
  check(asked(3100000) == "{\"op\":\"snapshot\"}" && answer(true, "{\"version\":1}") && v.finished() == Viewer::Went::Unsure && v.finished() == Viewer::Went::Nowhere, "says once how it went");
  check(v.ask("{\"op\":\"disconnect\"}") && asked(3200000) == "{\"op\":\"snapshot\"}" && answer(true, "{\"version\":1}") && asked(5200000) == "{\"op\":\"disconnect\"}", "leaves Tsuki's two seconds between requests");
  answer(true, "{\"version\":1,\"accepted\":true}"); asked(5300000);
  check(v.finished() == Viewer::Went::Accepted && v.busy() && !v.ask("{\"op\":\"end\"}"), "and nothing more once the stream ends");
  v.asks = false;
  check(asked(99000000).empty(), "never asks without the sandbox");
}

static std::deque<Point> history() {
  std::deque<Point> all;
  for (int i = 0; i < 100; ++i) {
    Point p;
    for (int g = 0; g < GRAPH_COUNT; ++g) {
      const SceneValue v = sceneValue(g, i);
      p.main[g] = {v.mean, v.mean - v.spread, v.mean + v.spread, true};
      p.second[g] = sceneSecond(g, i);
    }
    all.push_back(p);
  }
  return all;
}
static const uint32_t FORKS = 1u << IncomingFrametime | 1u << Bandwidth | 1u << NetworkLatency | 1u << NetworkJitter | 1u << NetworkDrops | 1u << RenderingFrametime |
  1u << HostLatency | 1u << Reassembly | 1u << DecodingTime | 1u << QueueDepth | 1u << RenderingTime | 1u << ClientDrops, DEFAULTS = FORKS | 1u << FrameQueue;

static void pictures() {
  const auto points = history();
  StreamInfo info; info.width = 2560; info.height = 1440; info.fps = 120; info.format = 0x0200; info.hdr = true; info.vrr = true; info.timestamp = false; info.upscaler = L"FSR"; info.graphics = L"Vulkan";
  Cost cost; cost.add(2.31f, 50); cost.add(3.9f, 50);
  for (bool tv : {false, true}) {
    Ink ink(tv);
    check(ink.ok && ink.width(L"Incoming frametime", {15}) > 80, "the typefaces load");
    Card card(ink);
    Canvas c(ink);
    const std::string name = std::string(PICTURES) + (tv ? "/graphs-tv" : "/graphs-desktop");
    Look look; look.visible = DEFAULTS;
    card.paint(c, points, look, info, cost, cost, 1, 2560, 1440);
    savePng((name + "-default.png").c_str(), c.pixels(), c.width, c.height);
    look.visible = FORKS; // to compare with the fork's
    check(card.paint(c, points, look, info, cost, cost, 1, 2560, 1440) && c.width == 652 + 28, "two columns, as wide as the fork's");
    check(savePng((name + ".png").c_str(), c.pixels(), c.width, c.height), "saves the picture");
    bool premultiplied = true;
    for (int i = 0; i < c.width * c.height; ++i) {
      const uint32_t p = c.pixels()[i], a = p >> 24;
      premultiplied &= (p & 255) <= a && (p >> 8 & 255) <= a && (p >> 16 & 255) <= a;
    }
    check(premultiplied, "colors are premultiplied, as Tsuki needs");
    // Painted over its own backdrop, the same input gives the same picture
    std::vector<uint32_t> first(c.pixels(), c.pixels() + c.width * c.height);
    check(card.paint(c, points, look, info, cost, cost, 1, 2560, 1440) && !std::memcmp(first.data(), c.pixels(), first.size() * 4), "the second card starts from the kept backdrop");
    look.visible = 1u << CaptureToDisplay;
    auto renamed = points;
    card.paint(c, points, look, info, cost, cost, 1, 2560, 1440); first.assign(c.pixels(), c.pixels() + c.width * c.height);
    renamed.back().end = CaptureEnd::Render;
    check(card.paint(c, renamed, look, info, cost, cost, 1, 2560, 1440) && std::memcmp(first.data(), c.pixels(), first.size() * 4), "the capture latency's name follows what is measured");
    look.visible = (1u << GRAPH_COUNT) - 1;
    check(card.paint(c, points, look, info, cost, cost, 1, 2560, 1440) && c.height < 1440, "all 18 graphs fit in 1440p");
    savePng((name + "-every.png").c_str(), c.pixels(), c.width, c.height);
    look.visible &= ~(1u << FrameQueue); // the fork doesn't have it
    card.paint(c, points, look, info, cost, cost, 1, 2560, 1440);
    savePng((name + "-all.png").c_str(), c.pixels(), c.width, c.height);
    check(card.paint(c, points, look, info, cost, cost, 2, 3840, 2160) && c.height <= 2160, "and shrink to fit 4K at 200%");
    savePng((name + "-4k.png").c_str(), c.pixels(), c.width, c.height);
    check(card.paint(c, {}, look, info, {}, {}, 1, 2560, 1440), "draws without any numbers");
    savePng((name + "-empty.png").c_str(), c.pixels(), c.width, c.height);
    look.visible = 1u << Bandwidth; look.chips = false;
    check(card.paint(c, points, look, info, cost, cost, 1, 2560, 1440) && c.width == 332 + 28, "a single graph has the card to itself");
    look.visible = 0;
    check(!card.paint(c, points, look, info, cost, cost, 1, 2560, 1440), "nothing to draw without graphs or labels");
    look.visible = DEFAULTS; look.chips = true;
    card.paint(c, points, look, info, cost, cost, 1.33f, 2560, 1440);
    const double from = testMs();
    for (int i = 0; i < 20; ++i) card.paint(c, points, look, info, cost, cost, 1.33f, 2560, 1440);
    std::printf("the default graphs for 1440p take %.1f ms, five times a second, on a thread of their own\n", (testMs() - from) / 20);
  }
}

static uint64_t us() { return uint64_t(testMs() * 1000); }

struct Rig {
  TestScreen at{1920, 1080};
  const StreamingDrawMediaV1 *draw = nullptr; void *card = nullptr;
  uint32_t frame = 0; int drawn = 0; double worst = 0;
  StreamingLayerV1 out{};
  int32_t picture() {
    StreamingFrameMeta m{}; m.tags[0] = ++frame; m.tags[1] = frame * 750; m.reassembled_us = us();
    StreamingDrawFrameV1 f{}; at.lend(f); f.id = frame; f.frame = &m; f.now_us = us(); f.fresh = frame == 1;
    out.size = sizeof(out);
    const uint64_t t = us();
    const int32_t did = draw->layer(card, &f, &out);
    worst = std::max(worst, (us() - t) / 1000.0);
    drawn += did == 1;
    return did;
  }
  bool run(int ms) { // whether it shows at the end
    const uint64_t end = us() + uint64_t(ms) * 1000;
    while (us() < end) { check(picture() >= 0, "drawing works"); SDL_Delay(8); }
    return out.area[2] > 0;
  }
};

static void press(SDL_Keycode key, int mod) {
  SDL_Event e{}; e.type = SDL_KEYDOWN; e.key.keysym.sym = key; e.key.keysym.mod = Uint16(mod); e.key.state = SDL_PRESSED;
  SDL_PushEvent(&e);
}
static void button(uint8_t b, bool down) {
  SDL_Event e{}; e.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP; e.cbutton.button = b; e.cbutton.state = down;
  SDL_PushEvent(&e);
}

static void plugin(bool shownAtFirst) {
  void *dll = SDL_LoadObject(PLUGIN);
  auto get = dll ? reinterpret_cast<StreamingGetProviderV1>(SDL_LoadFunction(dll, "streaming_get_provider_v1")) : nullptr;
  check(get && !get("video-filter/1"), "the plugin loads");
  if (!get) return;
  Rig rig;
  check(rig.at.ready(), "there is a screen");
  rig.draw = reinterpret_cast<const StreamingDrawMediaV1 *>(get("video-draw/1"));
  auto *hooks = reinterpret_cast<const StreamingSessionHooksExV1 *>(get("session-hooks/1"));
  auto *input = reinterpret_cast<const StreamingMapperV1 *>(get("desktop-input/1"));
  StreamingSettingV1 settings[40] = {{"shows", "Text and graphs"}, {"size", "100%"}, {"history", "10 seconds"}, {"opacity", "75%"}, {"height", "Normal"}, {"position", "Right"}, {"chips", "true"}};
  int n = 7;
  for (const GraphSpec &g : GRAPHS) if (DEFAULTS >> g.id & 1) settings[n++] = {g.key, "true"};
  StreamingDrawOpenV1 info{}; rig.at.lend(info); const uint32_t backend = info.backend; info.base.settings = settings; info.base.width = 1920; info.base.height = 1080; info.base.fps = 120; info.base.format = 0x0100; info.backend = 77;
  check(!rig.draw->base.open(&info.base), "refuses a graphics API it doesn't know");
  info.backend = backend;
  rig.card = rig.draw->base.open(&info.base);
  void *hook = hooks->hooks.base.open(&info.base), *mapper = input->base.open(&info.base);
  check(rig.card && hook && mapper, "all parts open");
  if (!rig.card) return;
  auto asked = [&] { // whether it wants Tsuki's text switched
    StreamingFocusedEventV1 e{}; e.base.kind = STREAMING_FOCUSED_POLL;
    StreamingInputReportV1 r[4];
    const int32_t got = input->map(mapper, &e, r, 4);
    return got == 1 && r[0].base.kind == STREAMING_LOCAL_ACTION && r[0].base.x == STREAMING_LOCAL_STATS;
  };
  check(rig.run(700) == shownAtFirst, shownAtFirst ? "shows at once when Tsuki starts with stats" : "stays hidden until the stats show");
  if (shownAtFirst) check(rig.drawn >= 2 && rig.drawn <= 6, "a new card about five times a second");
  const int chord = KMOD_LCTRL | KMOD_LALT | KMOD_LSHIFT;
  press(SDLK_s, KMOD_LCTRL | KMOD_LALT);
  check(rig.run(300) == shownAtFirst, "other shortcuts change nothing");
  press(SDLK_s, chord);
  check(rig.run(400) != shownAtFirst, "Ctrl+Alt+Shift+S switches it");
  for (uint8_t b : {SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_X}) button(b, true);
  check(rig.run(400) == shownAtFirst, "Select+L1+R1+X switches it");
  for (uint8_t b : {SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_X}) button(b, false);
  auto toggled = reinterpret_cast<void (*)()>(SDL_LoadFunction(dll, "tsuki_graphs_stats_toggled_v1"));
  auto toggle = reinterpret_cast<int (*)()>(SDL_LoadFunction(dll, "tsuki_graphs_toggle_v1"));
  check(toggle && toggle() == 1 && rig.run(300) != shownAtFirst, "the in-stream menu switches it, and Tsuki's text");
  if (shownAtFirst) toggled();
  check(rig.run(300), "and is back");
  check(!asked(), "Tsuki's text is left alone");
  check(rig.out.area[0] + rig.out.area[2] > 0.999f && rig.out.area[0] > 0.6f && rig.out.area[1] == 0, "in the top right corner");
  {
    const std::vector<uint32_t> all = rig.at.read();
    int outside = 0, inside = 0;
    for (int y = 0; y < rig.at.H; ++y) for (int x = 0; x < rig.at.W; ++x) {
      const bool in = float(x) >= rig.out.area[0] * float(rig.at.W) - 1 && float(y) <= rig.out.area[3] * float(rig.at.H) + 1;
      if (all[size_t(y) * rig.at.W + x]) (in ? inside : outside)++;
    }
    check(inside > 100000 && outside == 0, "draws inside its area only");
    savePng(PICTURES "/graphs-plugin.png", all.data(), rig.at.W, rig.at.H);
  }
  // Settings that change during the stream
  auto live = reinterpret_cast<TsukiGetLiveV1>(SDL_LoadFunction(dll, "tsuki_live_v1"))();
  char text[32];
  check(live->get(live->self, "position", text, 32) == 5 && !std::strcmp(text, "Right") && live->get(live->self, "nothing", text, 32) == -1, "its settings can be read");
  check(live->set(live->self, "position", "Left") == 1 && rig.run(400) && rig.out.area[0] == 0, "and changed");
  live->set(live->self, "shows", "Graphs only");
  check(rig.run(300) && asked() && !asked() && rig.run(200), "graphs only asks Tsuki to hide its text, once, and stays");
  press(SDLK_s, chord);
  check(!rig.run(300) && asked() && !asked() && !rig.run(100), "the shortcut hides the graphs, and the text goes away again");
  press(SDLK_s, chord);
  check(rig.run(300) && asked(), "and shows them again");
  check(toggle() == 0 && !rig.run(300) && !asked() && toggle() == 0 && rig.run(300), "the menu switches the graphs without the text");
  std::printf("the slowest call took %.2f ms\n", rig.worst);
  rig.at.finish();
  input->base.close(mapper);
  hooks->hooks.base.close(hook);
  rig.draw->base.close(rig.card);
  check(live->get(live->self, "position", text, 32) == -1, "no settings without a stream");
  for (int i = 0; i < 10; ++i) { void *again = rig.draw->base.open(&info.base); check(again != nullptr, "opens again"); rig.draw->base.close(again); }
}

int main(int count, char **) {
  SDL_SetMainReady();
  SDL_Init(SDL_INIT_EVENTS);
  std::filesystem::create_directories(PICTURES);
  if (count == 1) { numbers(); passedOn(); pictures(); }
  plugin(count > 1); // the second run is started with --stats
  SDL_Quit();
  return finish("graphs");
}
