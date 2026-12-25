// Fixed input to numbers and to a picture, then the finished plugin on a real
// D3D11 device. Pictures go to build/pictures for a person to look at.
#include "graphs.h"
#include <cstdlib>
#include <d3d11.h>
#include "check.h"
#include "draw_provider.h"
#include "save_png.h"

static bool about(float a, float b, float within = 0.01f) { return std::fabs(a - b) <= within; }

static void numbers() {
  Feed f;
  f.start();
  f.counters({});
  f.take(0.1);
  // Ten frames, 8 ms apart but for one 20 ms late, with 1000 bytes each
  uint64_t at = 1000000;
  for (int i = 0; i < 10; ++i) {
    at += i == 5 ? 28000 : 8000;
    f.arrival({uint32_t(i), 0, 1000, 0, 12, 3, at - 500, at});
    f.decode({uint32_t(i), 0, at, at + 2500});
  }
  M7CountersV1 c{};
  c.wire_bytes = 125000; c.queue_depth = 2; c.frames_lost = 1; c.skipped = 2; c.queue_drops = 1;
  f.counters(c);
  Point p = f.take(0.1);
  check(p.network.has && about(p.network.mean, 92 / 9.0f) && about(p.network.low, 8) && about(p.network.high, 28), "frame times, with the late frame kept visible");
  check(about(p.wire.mean, 10) && about(p.video.mean, 0.8f), "bandwidth in Mbps");
  check(about(p.latency.mean, 12) && about(p.jitter.mean, 3) && about(p.decoding.mean, 2.5f), "latency, jitter and decoding time");
  check(about(p.lost.mean, 1) && about(p.dropped.mean, 3) && about(p.queue.high, 2), "lost, dropped and queued frames");
  p = f.take(0.1);
  check(!p.network.has && !p.decoding.has && about(p.wire.mean, 0) && about(p.lost.mean, 0), "nothing is repeated without new input");
  f.gap();
  f.arrival({20, 0, 1000, 0, 12, 3, 0, at + 900000});
  check(!f.take(0.1).network.has, "a gap in the reports is not a slow frame");

  // A sound card that runs 0.1% fast, then a gap
  for (int i = 0; i <= 100; ++i) f.clock({uint64_t(i * 480.48), uint64_t(5000000 + i * 10000), 48000, 1});
  p = f.take(0.1);
  check(about(p.audio.high, 1.0f, 0.02f) && about(p.audio.low, 0, 0.02f) && p.gaps.mean == 0, "audio drifts one millisecond in a second");
  f.clock({50000, 6100000, 48000, 2});
  p = f.take(0.1);
  check(about(p.audio.mean, 0) && p.gaps.mean == 1, "a gap counts once and starts over");
  f.stop();

  // Outside a stream the pictures themselves are the source
  M7FrameMeta m{};
  for (uint32_t i = 1; i < 5; ++i) { m.tags[0] = i; m.reassembled_us = 9000000 + i * 16667; f.shown(m, nullptr); f.shown(m, nullptr); }
  check(about(f.take(0.1).network.mean, 16.667f), "frame times without a stream, once per picture");
  TimestampStats s{}; s.active = 1; s.frames = 7; s.buffer_us = 9000; s.lateness_us = 4000;
  f.shown(m, &s); f.shown(m, &s);
  p = f.take(0.1);
  check(about(p.buffer.mean, 9) && about(p.lateness.mean, 4), "Timestamp Pacing's numbers");
}

static Value v(float mean, float spread = 0) { Value x; x.mean = mean; x.low = mean - spread; x.high = mean + spread; x.has = true; return x; }
static std::deque<Point> history() {
  std::deque<Point> all;
  for (int i = 0; i < 100; ++i) {
    Point p;
    const float wave = std::sin(i * 0.2f);
    p.network = v(8.3f + (i == 60 ? 12 : 0), i % 17 == 0 ? 5.0f : 1.0f);
    p.video = v(62 + wave * 8); p.wire = v(74 + wave * 9);
    p.latency = v(7 + (i > 70 ? 6 : 0)); p.jitter = v(1.5f + wave);
    p.lost = v(i == 30 || i == 61 ? 2.0f : 0); p.dropped = v(i == 62 ? 1.0f : 0);
    if (i < 40 || i > 50) p.decoding = v(1.8f + 0.3f * wave, 0.6f); // a hole
    p.queue = v(float(i % 20 == 0));
    p.audio = v(i * 0.03f - 1); p.gaps = v(float(i == 45));
    p.lateness = v(4 + 2 * wave, 1.5f); p.buffer = v(8);
    all.push_back(p);
  }
  return all;
}

static void picture() {
  Look look; look.visible = (1u << GRAPH_COUNT) - 1;
  auto c = paint(history(), look, 1, 1888, 1048);
  check(c && c->width == 328 && c->height > 500 && c->height <= 1048, "one column on a 1080p window");
  if (c) check(savePng(PICTURES "/graphs.png", c->pixels(), c->width, c->height), "saves the picture");
  bool premultiplied = true;
  if (c) for (int i = 0; i < c->width * c->height; ++i) {
    const uint32_t p = c->pixels()[i], a = p >> 24;
    premultiplied &= (p & 255) <= a && (p >> 8 & 255) <= a && (p >> 16 & 255) <= a;
  }
  check(premultiplied, "colours are premultiplied, as Tsuki needs");
  auto wide = paint(history(), look, 1.33f, 1240, 680);
  check(wide && wide->width > wide->height && wide->height <= 680 && wide->width <= 1240, "two columns when one is too tall");
  if (wide) savePng(PICTURES "/graphs-two-columns.png", wide->pixels(), wide->width, wide->height);
  auto tiny = paint(history(), look, 1, 200, 100);
  check(tiny && tiny->width <= 200 && tiny->height <= 100, "shrinks into a tiny window");
  auto empty = paint({}, look, 1, 1888, 1048);
  check(empty != nullptr, "draws without any numbers");
  look.visible = 0;
  check(!paint(history(), look, 1, 1888, 1048), "nothing to draw without graphs");
  LARGE_INTEGER a, b, hz; QueryPerformanceFrequency(&hz);
  look.visible = (1u << GRAPH_COUNT) - 1;
  const auto h = history();
  QueryPerformanceCounter(&a);
  for (int i = 0; i < 20; ++i) paint(h, look, 1.33f, 2500, 1400);
  QueryPerformanceCounter(&b);
  std::printf("painting eight graphs for 1440p takes %.1f ms, five times a second, on a thread of its own\n", (b.QuadPart - a.QuadPart) * 50.0 / hz.QuadPart);
}

static uint64_t us() { LARGE_INTEGER t, hz; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&hz); return uint64_t(double(t.QuadPart) * 1e6 / hz.QuadPart); }

static void plugin() {
  HMODULE dll = LoadLibraryA(PLUGIN);
  auto get = dll ? reinterpret_cast<M7GetProviderV1>(reinterpret_cast<void *>(GetProcAddress(dll, "m7_get_provider_v1"))) : nullptr;
  check(get && !get("video-filter/1"), "the plugin loads");
  if (!get) return;
  auto *draw = reinterpret_cast<const M7DrawMediaV1 *>(get("video-draw/1"));
  auto *hooks = reinterpret_cast<const M7SessionHooksExV1 *>(get("session-hooks/1"));
  ID3D11Device *device = nullptr; ID3D11DeviceContext *ctx = nullptr;
  if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &ctx))) { check(false, "D3D11"); return; }
  const UINT W = 1280, H = 720;
  D3D11_TEXTURE2D_DESC d{}; d.Width = W; d.Height = H; d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_RENDER_TARGET;
  ID3D11Texture2D *surface = nullptr, *copy = nullptr; ID3D11RenderTargetView *target = nullptr;
  device->CreateTexture2D(&d, nullptr, &surface); device->CreateRenderTargetView(surface, nullptr, &target);
  d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  device->CreateTexture2D(&d, nullptr, &copy);

  const M7SettingV1 settings[] = {{"queue", "true"}, {"audio", "true"}, {nullptr, nullptr}};
  M7DrawOpenV1 info{}; info.base.size = sizeof(info); info.base.settings = settings; info.device = device; info.backend = 77;
  check(!draw->base.open(&info.base), "refuses a graphics API it doesn't know");
  info.backend = M7_DRAW_D3D11;
  void *card = draw->base.open(&info.base);
  void *hook = hooks->hooks.base.open(&info.base);
  check(card && hook, "both halves open");
  if (!card || !hook) return;
  M7CountersV1 c{};
  int drawn = 0; uint32_t frame = 0; double worst = 0;
  M7LayerV1 out{};
  const uint64_t end = us() + 1500000;
  while (us() < end) {
    const uint64_t now = us();
    ++frame;
    const M7ArrivalV1 a{frame, 0, 60000, 0, 9, 2, now - 700, now}; hooks->hooks.arrival(hook, &a, nullptr);
    const M7DecodedV1 e{frame, 0, now, now + 1900}; hooks->hooks.decoded(hook, &e);
    c.wire_bytes += 70000; if (frame == 60) c.frames_lost = 2;
    if (frame % 5 == 0) hooks->counters(hook, &c);
    M7FrameMeta m{}; m.tags[0] = frame; m.reassembled_us = now;
    M7DrawFrameV1 f{}; f.size = sizeof(f); f.id = frame; f.frame = &m; f.now_us = now; f.width = W; f.height = H; f.context = ctx; f.target = target; f.fresh = frame == 1;
    ctx->ClearState();
    ctx->OMSetRenderTargets(1, &target, nullptr);
    const D3D11_VIEWPORT port{0, 0, float(W), float(H), 0, 1}; ctx->RSSetViewports(1, &port);
    out.size = sizeof(out);
    const uint64_t t = us();
    const int32_t did = draw->layer(card, &f, &out);
    worst = std::max(worst, (us() - t) / 1000.0);
    if (did == 1) ++drawn;
    check(did >= 0, "drawing works");
    Sleep(8);
  }
  std::printf("%d new cards for %u pictures, the slowest call took %.2f ms\n", drawn, frame, worst);
  check(drawn >= 4 && drawn <= 9, "a new card about five times a second");
  check(out.area[0] + out.area[2] < 1 && out.area[0] > 0.5f && out.area[1] > 0 && out.area[1] + out.area[3] <= 1, "in the top right corner");
  ctx->CopyResource(copy, surface);
  D3D11_MAPPED_SUBRESOURCE map;
  if (SUCCEEDED(ctx->Map(copy, 0, D3D11_MAP_READ, 0, &map))) {
    std::vector<uint32_t> bgra(size_t(W) * H);
    int outside = 0, inside = 0;
    for (UINT y = 0; y < H; ++y) for (UINT x = 0; x < W; ++x) {
      const uint32_t p = reinterpret_cast<const uint32_t *>(static_cast<const uint8_t *>(map.pData) + y * map.RowPitch)[x];
      bgra[y * W + x] = (p & 0xff00ff00) | (p & 255) << 16 | (p >> 16 & 255);
      const bool in = x >= out.area[0] * W - 1 && x <= (out.area[0] + out.area[2]) * W + 1 && y >= out.area[1] * H - 1 && y <= (out.area[1] + out.area[3]) * H + 1;
      if (p) (in ? inside : outside)++;
    }
    ctx->Unmap(copy, 0);
    check(inside > 50000 && outside == 0, "draws inside its area only");
    savePng(PICTURES "/graphs-plugin.png", bgra.data(), W, H);
  }
  auto show = reinterpret_cast<int (*)(int)>(reinterpret_cast<void *>(GetProcAddress(dll, "tsuki_graphs_show_v1")));
  check(show && show(-1) == 1 && show(0) == 0, "the menu can hide it");
  M7FrameMeta m{};
  M7DrawFrameV1 f{}; f.size = sizeof(f); f.frame = &m; f.width = W; f.height = H; f.context = ctx; f.target = target;
  check(draw->layer(card, &f, &out) == 0 && out.area[2] == 0, "hidden takes no space");
  hooks->hooks.base.close(hook);
  draw->base.close(card);
  for (int i = 0; i < 10; ++i) { void *again = draw->base.open(&info.base); check(again != nullptr, "opens again"); draw->base.close(again); }
  target->Release(); surface->Release(); copy->Release(); ctx->Release();
  check(device->Release() == 0, "leaves nothing behind on the graphics card");
}

int main() {
  CreateDirectoryA(PICTURES, nullptr);
  Gdi gdi;
  numbers();
  picture();
  plugin();
  return finish("graphs");
}
