// Fixed input to numbers and to pictures, then the finished plugin on a real
// D3D11 device. Pictures go to build/pictures for a person to look at.
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <cstdlib>
#include <d3d11.h>
#include <memory>
#include "card.h"
#include "check.h"
#include "live.h"
#include "draw_provider.h"
#include "provider_extensions.h"
#include "save_png.h"
#include "scene.h"

static bool about(float a, float b, float within = 0.01f) { return std::fabs(a - b) <= within; }

// The capture latency, under the name that Tsuki's stats have for it
static void capture() {
  std::unique_ptr<Feed> feed(new Feed);
  Feed &f = *feed;
  auto run = [&](bool vsync, bool vrr, uint32_t kind, uint32_t from, uint64_t at) { // twenty frames, each captured 8 ms before it is drawn
    f.mode(vsync, vrr, {});
    for (uint32_t i = from; i < from + 20; ++i, at += 8000) {
      M7FrameMeta m{}; m.tags[0] = i; m.tags[1] = i * 720; m.receive_us = m.reassembled_us = at - 2000; m.modeled_lead_us = 6000;
      f.drawing(i, m, at, nullptr);
      f.presentation({i, at + 1000, at + 1500, M7_PRESENT_CALL, 0, 0, 0, 0, 0});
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
  p = run(false, true, M7_REFRESH, 21, 2000000);
  check(p.end == CaptureEnd::Present && about(p.main[CaptureToDisplay].high, 13), "with a refresh it ends there");
  p = run(false, true, M7_DISPLAY, 41, 3000000);
  check(is(p, CaptureEnd::Render, 13) && named(p, L"Capture-to-Render"), "with a display time it ends there");
  p = run(false, true, 0, 61, 4000000);
  check(p.end == CaptureEnd::Render, "a second without display times changes nothing");
  p = run(false, true, 0, 81, 6000000);
  check(is(p, CaptureEnd::Submit, 9), "two seconds do");
  f.stop();
  f.start();
  p = run(true, false, 0, 1, 1000000);
  check(is(p, CaptureEnd::Waiting, 0) && named(p, L"Capture-to-Display"), "with V-Sync at a fixed rate it waits for a refresh");
  p = run(true, false, M7_REFRESH, 21, 2000000);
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
  auto meta = [](uint32_t n, uint64_t us) { M7FrameMeta m{}; m.tags[0] = n; m.tags[1] = n * 720; m.tags[2] = 1; m.receive_us = us - 1500; m.reassembled_us = us; m.decode_submit_us = us; m.modeled_lead_us = 6000 + 4200; return m; };
  for (uint32_t i = 1; i <= 10; ++i) {
    at += i == 6 ? 28000 : 8000;
    f.arrival({i, i * 720, 1000, 0, 12, 3, at - 1500, at});
    f.decode({i, i * 720, at, at + 2500});
    f.drawing(i, meta(i, at), at + 3000, nullptr);
    f.presentation({i, at + 4000, at + 4300, M7_PRESENT_CALL, 0, 0, 0, 0, 0});
    f.presentation({i, at + 4300, 0, M7_SUBMISSION, i, i * 720, 1, 0, 0});
    f.presentation({i, at + 9000, at + 9100, M7_DISPLAY, 0, 0, 0, 0, 0});
  }
  M7CountersV1 c{};
  c.wire_bytes = 125000; c.queue_depth = 2; c.frames_lost = 1; c.skipped = 2; c.queue_drops = 1;
  f.counters(c);
  Point p = f.take(0.1);
  auto is = [&](GraphId id, float mean, float within = 0.01f) { return p.main[id].has && about(p.main[id].mean, mean, within); };
  check(is(IncomingFrametime, 92 / 9.0f) && about(p.main[IncomingFrametime].low, 8) && about(p.main[IncomingFrametime].high, 28), "frame times, with the late frame kept visible");
  check(is(Bandwidth, 10) && about(p.second[Bandwidth], 0.8f), "bandwidth in Mbps");
  check(is(NetworkLatency, 12) && is(NetworkJitter, 3) && is(DecodingTime, 2.5f) && is(Reassembly, 1.5f) && is(DecodingFrametime, 92 / 9.0f), "latency, jitter, decoding and reassembly time");
  check(is(NetworkDrops, 1) && is(QueueDepth, 2), "lost and queued frames");
  check(is(ClientDrops, 0), "frames skipped before decoding are not dropped by pacing");
  check(is(FrameQueue, 1.5f), "the wait after decoding, up to the scheduled handover");
  check(is(HostLatency, 4.2f), "the host's processing latency, without the network's part");
  check(is(RenderingFrametime, 92 / 9.0f) && is(RenderingTime, 0.3f), "time between pictures, and to hand one over");
  check(is(CaptureToDisplay, 10.2f + 1.5f + 9) && p.estimated && p.end == CaptureEnd::Render, "capture to when it was shown, marked as an estimate");
  // Frame 6 was 20 ms late against the host's even timestamps, and the rest stay late by that
  check(about(p.main[Lateness].high, 20) && about(p.main[Lateness].low, 0), "lateness against the host's timestamps");
  check(about(p.main[PresentedSmoothness].high, 20) && about(p.second[PresentedSmoothness], 0), "uneven pictures from an even host");
  check(p.main[IncomingSmoothness].has && about(p.main[IncomingSmoothness].mean, 100), "the host's smoothness score");
  check(!p.main[PacingBuffer].has && !p.main[AudioBuffer].has && !p.main[VrrSmoothness].has, "nothing is made up for plugins that aren't there");
  p = f.take(0.1);
  check(is(IncomingFrametime, 100) && is(DecodingTime, 2.5f) && is(Bandwidth, 0) && is(NetworkDrops, 0), "a pause shows as a slow frame, and times keep their last value");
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
    if (i != 8) f.presentation({i, 0, 0, M7_SUBMISSION, i, i * 720, i != 6, 0, 0});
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
    M7FrameMeta m = meta(i, us); m.tags[1] = i * 1500; m.modeled_lead_us = 0;
    f.drawing(i, m, us, s.get()); f.drawing(i, m, us, s.get());
    TimestampFrame t{}; t.id = i; t.submitted_us = us + 5000; t.rtp = m.tags[1]; t.drawing_us = 900; t.flags = TS_PACED | TS_VBLANK | TS_PLANNED | (i == 5 ? TS_REANCHORED : 0);
    t.lateness_us = 4000; t.buffer_us = 9000; t.correction_us = -300; t.vblank_wait_us = 2000; t.trim_us = -500; t.error_us = 40; t.lead_us = 1200;
    s->queue_us[s->count % 64] = 700;
    s->recent[s->count++ % 64] = t;
  }
  p = f.take(0.1);
  check(is(IncomingFrametime, 16.667f) && is(RenderingFrametime, 16.667f) && is(RenderingTime, 0.9f) && is(FrameQueue, 0.7f), "a clip without a stream, once per picture");
  check(is(PacingBuffer, 4) && about(p.second[PacingBuffer], 9) && is(SmoothingShift, -0.3f) && about(p.second[SmoothingShift], 1) && is(VblankWait, 2) &&
        about(p.second[VblankWait], -0.5f) && is(ScheduleError, 0.04f) && is(ReleaseToPresent, 0.9f) && about(p.second[ReleaseToPresent], 1.2f), "Timestamp Pacing's numbers");

  AudioStatsMap writer;
  check(writer.open(GetCurrentProcessId(), true) && f.audio.open(GetCurrentProcessId(), false), "sound numbers are shared between processes");
  if (writer.stats && f.audio.stats) {
    writer.stats->target_ms = 30; writer.stats->underruns = 2; writer.stats->refused = 1;
    for (int i = 0; i < 5; ++i) writer.stats->add({i ? 10.0f : 0, 10, 25.0f + float(i)});
    p = f.take(0.1);
    check(is(AudioBuffer, 27) && about(p.second[AudioBuffer], 30) && is(AudioTrouble, 3) && about(p.second[AudioTrouble], 2) && is(AudioDevice, 10) && about(p.second[AudioDevice], 10), "sound buffer, gaps and device timing");
    p = f.take(0.1);
    check(is(AudioTrouble, 0), "a gap counts once");
  }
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
  StreamInfo info; info.width = 2560; info.height = 1440; info.fps = 120; info.format = 0x0200; info.hdr = true; info.vrr = true; info.timestamp = false; info.upscaler = L"FSR";
  Cost cost; cost.add(2.31f, 50); cost.add(3.9f, 50);
  for (bool tv : {false, true}) {
    Ink ink(tv);
    check(ink.ok && ink.width(L"Incoming frametime", {15}) > 80, tv ? "the fork's typefaces load" : "Windows' typeface loads");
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
    check(card.paint(c, points, look, info, cost, cost, 1, 2560, 1440) && c.height < 1440, "all 27 graphs fit in 1440p");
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
    LARGE_INTEGER a, b, hz; QueryPerformanceFrequency(&hz);
    look.visible = DEFAULTS; look.chips = true;
    card.paint(c, points, look, info, cost, cost, 1.33f, 2560, 1440);
    QueryPerformanceCounter(&a);
    for (int i = 0; i < 20; ++i) card.paint(c, points, look, info, cost, cost, 1.33f, 2560, 1440);
    QueryPerformanceCounter(&b);
    std::printf("the default graphs for 1440p take %.1f ms, five times a second, on a thread of their own\n", (b.QuadPart - a.QuadPart) * 50.0 / hz.QuadPart);
  }
}

static uint64_t us() { LARGE_INTEGER t, hz; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&hz); return uint64_t(double(t.QuadPart) * 1e6 / hz.QuadPart); }

struct Rig {
  const UINT W = 1920, H = 1080;
  ID3D11Device *device = nullptr; ID3D11DeviceContext *ctx = nullptr;
  ID3D11Texture2D *surface = nullptr, *copy = nullptr; ID3D11RenderTargetView *target = nullptr;
  const M7DrawMediaV1 *draw = nullptr; void *card = nullptr;
  uint32_t frame = 0; int drawn = 0; double worst = 0;
  M7LayerV1 out{};
  bool open() {
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &ctx))) return false;
    D3D11_TEXTURE2D_DESC d{}; d.Width = W; d.Height = H; d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_RENDER_TARGET;
    device->CreateTexture2D(&d, nullptr, &surface); device->CreateRenderTargetView(surface, nullptr, &target);
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    device->CreateTexture2D(&d, nullptr, &copy);
    return copy && target;
  }
  int32_t picture() {
    M7FrameMeta m{}; m.tags[0] = ++frame; m.tags[1] = frame * 750; m.reassembled_us = us();
    M7DrawFrameV1 f{}; f.size = sizeof(f); f.id = frame; f.frame = &m; f.now_us = us(); f.width = W; f.height = H; f.context = ctx; f.target = target; f.fresh = frame == 1;
    ctx->ClearState();
    ctx->OMSetRenderTargets(1, &target, nullptr);
    const D3D11_VIEWPORT port{0, 0, float(W), float(H), 0, 1}; ctx->RSSetViewports(1, &port);
    out.size = sizeof(out);
    const uint64_t t = us();
    const int32_t did = draw->layer(card, &f, &out);
    worst = std::max(worst, (us() - t) / 1000.0);
    drawn += did == 1;
    return did;
  }
  bool run(int ms) { // whether it shows at the end
    const uint64_t end = us() + uint64_t(ms) * 1000;
    while (us() < end) { check(picture() >= 0, "drawing works"); Sleep(8); }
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
  HMODULE dll = LoadLibraryA(PLUGIN);
  auto get = dll ? reinterpret_cast<M7GetProviderV1>(reinterpret_cast<void *>(GetProcAddress(dll, "m7_get_provider_v1"))) : nullptr;
  check(get && !get("video-filter/1"), "the plugin loads");
  if (!get) return;
  Rig rig;
  check(rig.open(), "D3D11");
  rig.draw = reinterpret_cast<const M7DrawMediaV1 *>(get("video-draw/1"));
  auto *hooks = reinterpret_cast<const M7SessionHooksExV1 *>(get("session-hooks/1"));
  auto *input = reinterpret_cast<const M7MapperV1 *>(get("desktop-input/1"));
  M7SettingV1 settings[40] = {{"look", "Gamepad UI"}, {"shows", "Text and graphs"}, {"size", "100%"}, {"history", "10 seconds"}, {"opacity", "75%"}, {"height", "Normal"}, {"position", "Right"}, {"chips", "true"}};
  int n = 8;
  for (const GraphSpec &g : GRAPHS) if (DEFAULTS >> g.id & 1) settings[n++] = {g.key, "true"};
  M7DrawOpenV1 info{}; info.base.size = sizeof(info); info.base.settings = settings; info.base.width = 1920; info.base.height = 1080; info.base.fps = 120; info.base.format = 0x0100; info.device = rig.device; info.backend = 77;
  check(!rig.draw->base.open(&info.base), "refuses a graphics API it doesn't know");
  info.backend = M7_DRAW_D3D11;
  rig.card = rig.draw->base.open(&info.base);
  void *hook = hooks->hooks.base.open(&info.base), *mapper = input->base.open(&info.base);
  check(rig.card && hook && mapper, "all parts open");
  if (!rig.card) return;
  auto asked = [&] { // whether it wants Tsuki's text switched
    M7FocusedEventV1 e{}; e.base.kind = M7_FOCUSED_POLL;
    M7InputReportV1 r[4];
    const int32_t got = input->map(mapper, &e, r, 4);
    return got == 1 && r[0].base.kind == M7_LOCAL_ACTION && r[0].base.x == M7_LOCAL_STATS;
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
  auto toggled = reinterpret_cast<void (*)()>(reinterpret_cast<void *>(GetProcAddress(dll, "tsuki_graphs_stats_toggled_v1")));
  auto toggle = reinterpret_cast<int (*)()>(reinterpret_cast<void *>(GetProcAddress(dll, "tsuki_graphs_toggle_v1")));
  check(toggle && toggle() == 1 && rig.run(300) != shownAtFirst, "the in-stream menu switches it, and Tsuki's text");
  if (shownAtFirst) toggled();
  check(rig.run(300), "and is back");
  check(!asked(), "Tsuki's text is left alone");
  check(rig.out.area[0] + rig.out.area[2] > 0.999f && rig.out.area[0] > 0.6f && rig.out.area[1] == 0, "in the top right corner");
  rig.ctx->CopyResource(rig.copy, rig.surface);
  D3D11_MAPPED_SUBRESOURCE map;
  if (SUCCEEDED(rig.ctx->Map(rig.copy, 0, D3D11_MAP_READ, 0, &map))) {
    std::vector<uint32_t> bgra(size_t(rig.W) * rig.H);
    int outside = 0, inside = 0;
    for (UINT y = 0; y < rig.H; ++y) for (UINT x = 0; x < rig.W; ++x) {
      const uint32_t p = reinterpret_cast<const uint32_t *>(static_cast<const uint8_t *>(map.pData) + y * map.RowPitch)[x];
      bgra[y * rig.W + x] = (p & 0xff00ff00) | (p & 255) << 16 | (p >> 16 & 255);
      const bool in = x >= rig.out.area[0] * rig.W - 1 && y <= rig.out.area[3] * rig.H + 1;
      if (p) (in ? inside : outside)++;
    }
    rig.ctx->Unmap(rig.copy, 0);
    check(inside > 100000 && outside == 0, "draws inside its area only");
    savePng(PICTURES "/graphs-plugin.png", bgra.data(), int(rig.W), int(rig.H));
  }
  // Settings that change during the stream
  auto live = reinterpret_cast<TsukiGetLiveV1>(reinterpret_cast<void *>(GetProcAddress(dll, "tsuki_live_v1")))();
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
  input->base.close(mapper);
  hooks->hooks.base.close(hook);
  rig.draw->base.close(rig.card);
  check(live->get(live->self, "position", text, 32) == -1, "no settings without a stream");
  for (int i = 0; i < 10; ++i) { void *again = rig.draw->base.open(&info.base); check(again != nullptr, "opens again"); rig.draw->base.close(again); }
  rig.target->Release(); rig.surface->Release(); rig.copy->Release(); rig.ctx->Release();
  check(rig.device->Release() == 0, "leaves nothing behind on the graphics card");
}

int main(int count, char **) {
  SDL_SetMainReady();
  SDL_Init(SDL_INIT_EVENTS);
  CreateDirectoryA(PICTURES, nullptr);
  if (count == 1) { numbers(); pictures(); }
  plugin(count > 1); // the second run is started with --stats
  SDL_Quit();
  return finish("graphs");
}
