// The menu in the finished plugin: opened with virtual controllers and keys,
// painted on a real device, while watching what would reach the game. The rules
// are in test_pages.cpp. PLUGIN is the DLL.
#define SDL_MAIN_HANDLED
#include "canvas.h"
#include <SDL.h>
#include <cmath>
#include <cstring>
#include <d3d11.h>
#include "check.h"
#include "draw_provider.h"
#include "players.h"
#include "save_png.h"
#include "virtual_pad.h"

static const UINT W = 1920, H = 1080;
struct Screen { // the drawing half on a real device
  ID3D11Device *device = nullptr; ID3D11DeviceContext *ctx = nullptr;
  ID3D11Texture2D *surface = nullptr, *copy = nullptr; ID3D11RenderTargetView *target = nullptr;
  const M7DrawMediaV1 *t; void *p = nullptr; M7LayerV1 out{};
  double slowest = 0;
  explicit Screen(const M7DrawMediaV1 *table) : t(table) {
    D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &ctx);
    D3D11_TEXTURE2D_DESC d{}; d.Width = W; d.Height = H; d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_RENDER_TARGET;
    device->CreateTexture2D(&d, nullptr, &surface); device->CreateRenderTargetView(surface, nullptr, &target);
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    device->CreateTexture2D(&d, nullptr, &copy);
  }
  bool open(const char *look, const char *keys = "Start+Select+L1+R1") {
    const M7SettingV1 settings[] = {{"look", look}, {"shortcut", keys}, {nullptr, nullptr}};
    M7DrawOpenV1 info{}; info.base.size = sizeof(info); info.base.settings = settings; info.device = device; info.backend = M7_DRAW_D3D11; p = t->base.open(&info.base); return p; }
  void close() { t->base.close(p); p = nullptr; out = {}; }
  int draw() {
    M7DrawFrameV1 f{}; f.size = sizeof(f); f.width = W; f.height = H; f.context = ctx; f.target = target;
    ctx->ClearState(); ctx->OMSetRenderTargets(1, &target, nullptr);
    const D3D11_VIEWPORT port{0, 0, float(W), float(H), 0, 1}; ctx->RSSetViewports(1, &port);
    LARGE_INTEGER a, b, hz; QueryPerformanceFrequency(&hz); QueryPerformanceCounter(&a);
    const int did = t->layer(p, &f, &out);
    QueryPerformanceCounter(&b);
    slowest = std::max(slowest, (b.QuadPart - a.QuadPart) * 1000.0 / hz.QuadPart);
    return did;
  }
  bool shown() const { return out.area[2] > 0; }
  // Draws like Tsuki, whenever asked, until nothing more is coming. Returns how often it drew.
  int settle() {
    int drawn = 0;
    for (int quiet = 0; quiet < 25; ++quiet) {
      const int did = draw();
      check(did >= 0, "drawing works");
      if (did) { ++drawn; quiet = 0; }
      Sleep(2);
    }
    check(!t->redraw(p, 0), "asks for nothing more");
    return drawn;
  }
  uint32_t pixel(int x, int y) {
    ctx->CopyResource(copy, surface);
    D3D11_MAPPED_SUBRESOURCE map;
    if (FAILED(ctx->Map(copy, 0, D3D11_MAP_READ, 0, &map))) return 0;
    const uint32_t c = reinterpret_cast<const uint32_t *>(static_cast<const uint8_t *>(map.pData) + UINT(y) * map.RowPitch)[x];
    ctx->Unmap(copy, 0);
    return c;
  }
  void save(const char *path) {
    ctx->CopyResource(copy, surface);
    D3D11_MAPPED_SUBRESOURCE map;
    if (FAILED(ctx->Map(copy, 0, D3D11_MAP_READ, 0, &map))) return;
    std::vector<uint32_t> bgra(size_t(W) * H);
    for (UINT y = 0; y < H; ++y) for (UINT x = 0; x < W; ++x) {
      const uint32_t c = reinterpret_cast<const uint32_t *>(static_cast<const uint8_t *>(map.pData) + y * map.RowPitch)[x];
      bgra[y * W + x] = (c & 0xff00ff00) | (c & 255) << 16 | (c >> 16 & 255);
    }
    ctx->Unmap(copy, 0);
    savePng(path, bgra.data(), int(W), int(H));
  }
  ~Screen() { if (p) close(); copy->Release(); target->Release(); surface->Release(); ctx->Release(); check(device->Release() == 0, "leaves nothing behind on the graphics card"); }
};
struct Window { // the input half, with Tsuki's rule for who gets an event
  const M7MapperV1 *t; void *p; Screen &screen; M7InputReportV1 out[16];
  Window(const M7MapperV1 *table, Screen &s) : t(table), screen(s) { p = t->base.open(nullptr); }
  ~Window() { t->base.close(p); }
  int send(uint32_t kind, uint32_t code, uint32_t modifiers = 0, int x = 0, int y = 0, uint32_t flags = 0, int dy = 0) {
    M7FocusedEventV1 e{}; e.base.kind = kind; e.base.code = code; e.base.modifiers = modifiers; e.base.width = W; e.base.height = H; e.base.x = x; e.base.y = y; e.base.dy = dy;
    e.base.flags = flags | (screen.shown() && kind != M7_FOCUSED_POLL ? uint32_t(M7_INPUT_LAYER) : 0);
    return t->map(p, &e, out, 16);
  }
  int key(uint32_t code, uint32_t modifiers = 0) { const int down = send(M7_KEY_DOWN, code, modifiers); send(M7_KEY_UP, code, modifiers); return down; }
  void shortcut(int down) { // Tsuki doesn't pass this one on, so it is only seen on its way in
    SDL_Event e{}; e.type = down ? SDL_KEYDOWN : SDL_KEYUP; e.key.keysym.scancode = SDL_SCANCODE_O; e.key.keysym.sym = SDLK_o; e.key.keysym.mod = KMOD_LCTRL | KMOD_LALT | KMOD_LSHIFT;
    SDL_PushEvent(&e);
  }
  int action() { const int n = send(M7_FOCUSED_POLL, 0); return n == 1 && out[0].base.kind == M7_LOCAL_ACTION ? out[0].base.x : -n; }
};

int main() {
  SDL_SetMainReady();
  CreateDirectoryA(PICTURES, nullptr);
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER)) { std::printf("SDL: %s\n", SDL_GetError()); return 1; }
  HMODULE dll = LoadLibraryA(PLUGIN);
  auto get = dll ? reinterpret_cast<M7GetProviderV1>(reinterpret_cast<void *>(GetProcAddress(dll, "m7_get_provider_v1"))) : nullptr;
  check(get != nullptr, "the plugin loads");
  if (!get) return finish("menu");
  const uint32_t DIMMED = 0xa8000000;
  for (const char *look : {"Desktop", "Gamepad UI"}) {
    const std::string name = std::string(PICTURES) + (*look == 'D' ? "/screen-desktop" : "/screen-tv");
    Virtual one("DualSense", 0x054c, 0x0ce6), two("Xbox", 0x045e, 0x028e);
    Plugin pads(reinterpret_cast<const M7PadSourceV2 *>(get("controller-source/1")), {{"steam", "false"}});
    Screen screen(reinterpret_cast<const M7DrawMediaV1 *>(get("video-draw/1")));
    auto chord = [&](Virtual &v, int down) { for (int b : {SDL_CONTROLLER_BUTTON_START, SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER}) v.button(b, down); };
    auto quiet = [&] { bool q = true; for (int i = 0; i < 2; ++i) { const M7PadV1 &s = pads.out[i].state; q &= !s.buttons && !s.lt && !s.rt && !s.lx && !s.ly && !s.rx && !s.ry; } return q; };
    auto tap = [&](Virtual &v, int b) { v.button(b, 1); pads.poll(); const bool q = quiet(); v.button(b, 0); pads.poll(); return q; };

    chord(one, 1); pads.poll();
    check(pads.out[0].state.buttons == CHORD, "without the menu the four buttons still disconnect");
    chord(one, 0); pads.poll();
    check(screen.open(look), "the drawing half opens");
    Window window(reinterpret_cast<const M7MapperV1 *>(get("desktop-input/1")), screen);
    check(screen.settle() == 0 && !screen.shown(), "nothing is drawn while it is closed");
    chord(two, 1); pads.poll();
    check(quiet() && pads.count() == 2, "opening it hides the four buttons, and nobody disconnects");
    check(screen.settle() >= 1 && screen.shown() && screen.out.flags == (M7_LAYER_POINTER | M7_LAYER_FOCUS) && screen.out.area[2] == 1 && screen.out.area[3] == 1, "shows the menu, which takes all input");
    check(screen.pixel(5, 5) == DIMMED && (screen.pixel(W / 2, H / 2) >> 24) > 0xf0, "over a darkened picture");
    screen.save((name + "-main.png").c_str());
    chord(two, 0); pads.poll();
    one.axis(SDL_CONTROLLER_AXIS_LEFTX, 30000); one.axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767); one.button(SDL_CONTROLLER_BUTTON_X, 1); pads.poll();
    check(quiet(), "the other player's buttons, sticks and triggers don't reach the game either");
    one.axis(SDL_CONTROLLER_AXIS_LEFTX, 0); one.axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768); one.button(SDL_CONTROLLER_BUTTON_X, 0); pads.poll();
    check(tap(one, SDL_CONTROLLER_BUTTON_DPAD_UP) && screen.settle() >= 1, "drawn again when the selection moves");
    check(tap(one, SDL_CONTROLLER_BUTTON_A) && screen.settle() == 1, "a new page");
    screen.save((name + "-advanced.png").c_str());
    check(tap(one, SDL_CONTROLLER_BUTTON_A) && screen.settle() == 0 && !screen.shown() && window.action() == M7_LOCAL_STATS, "the first row shows the stats, and closes the menu");

    window.shortcut(1); window.shortcut(0);
    check(screen.settle() >= 1 && screen.shown(), "Ctrl+Alt+Shift+O opens it");
    check(window.key(4) == 0 && window.send(M7_MOUSE_MOVE, 0, 0, 5, 5) == 0, "keys and the mouse stay in the menu");
    window.key(41); screen.settle();
    check(!screen.shown() && window.key(4) == M7_DESKTOP_DEFAULT, "Escape closes it, and keys are the game's again");
    // Gamepad mouse mode, from the menu
    chord(one, 1); pads.poll(); chord(one, 0); pads.poll();
    tap(one, SDL_CONTROLLER_BUTTON_DPAD_DOWN); tap(one, SDL_CONTROLLER_BUTTON_DPAD_DOWN); tap(one, SDL_CONTROLLER_BUTTON_A);
    screen.settle();
    check(screen.shown() && screen.out.flags == 0 && screen.out.area[0] == 0 && screen.out.area[2] < 0.3f && screen.out.area[1] + screen.out.area[3] > 0.999f, "mouse mode shows a note in the corner that takes no input");
    screen.save((name + "-mouse.png").c_str());
    one.axis(SDL_CONTROLLER_AXIS_RIGHTX, 30000); pads.poll(); SDL_Delay(30); pads.poll();
    const int moves = window.send(M7_FOCUSED_POLL, 0);
    check(moves == 1 && window.out[0].base.kind == M7_SEND_RELATIVE && window.out[0].base.x > 5 && quiet(), "and the stick moves the mouse");
    one.axis(SDL_CONTROLLER_AXIS_RIGHTX, 0); one.unplug(); pads.poll(); screen.settle();
    check(!screen.shown(), "until the controller is gone");
    std::printf("the slowest drawing call took %.2f ms\n", screen.slowest);
    // The stream ends with the menu open
    window.shortcut(1); screen.settle(); check(screen.shown(), "open at the end");
    screen.close();
    window.shortcut(1);
    check(window.key(18, 7) == M7_DESKTOP_DEFAULT, "without a picture there is no menu");
    for (int i = 0; i < 10; ++i) { check(screen.open(look), "opens again"); if (i % 2) screen.draw(); screen.close(); }
  }
  SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
  return finish("menu");
}
