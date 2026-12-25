// The menu in the finished plugin: opened and used with virtual controllers,
// keys and a mouse, while watching what would reach the game. PLUGIN is the DLL.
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
  bool open() { M7DrawOpenV1 info{}; info.base.size = sizeof(info); info.device = device; info.backend = M7_DRAW_D3D11; p = t->base.open(&info.base); return p; }
  void close() { t->base.close(p); p = nullptr; }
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
  Gdi gdi;
  {
    Virtual one("DualSense", 0x054c, 0x0ce6), two("Xbox", 0x045e, 0x028e);
    Plugin pads(reinterpret_cast<const M7PadSourceV2 *>(get("controller-source/1")), {{"steam", "false"}});
    Screen screen(reinterpret_cast<const M7DrawMediaV1 *>(get("video-draw/1")));
    auto chord = [&](Virtual &v, int down) { for (int b : {SDL_CONTROLLER_BUTTON_START, SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER}) v.button(b, down); };
    auto quiet = [&] { bool q = true; for (int i = 0; i < 2; ++i) { const M7PadV1 &s = pads.out[i].state; q &= !s.buttons && !s.lt && !s.rt && !s.lx && !s.ly && !s.rx && !s.ry; } return q; };
    auto tap = [&](Virtual &v, int b) { v.button(b, 1); pads.poll(); const bool q = quiet(); v.button(b, 0); pads.poll(); screen.draw(); return q; };

    chord(one, 1); pads.poll();
    check(pads.out[0].state.buttons == CHORD, "without the menu the four buttons still disconnect");
    chord(one, 0); pads.poll();
    check(screen.open(), "the drawing half opens");
    Window window(reinterpret_cast<const M7MapperV1 *>(get("desktop-input/1")), screen);
    check(screen.draw() == 0 && !screen.shown() && screen.t->redraw(screen.p, 0) == 0, "nothing is drawn while it is closed");

    // With a controller
    chord(two, 1); pads.poll();
    check(quiet() && pads.count() == 2, "opening it hides the four buttons, and nobody disconnects");
    check(screen.draw() == 1 && screen.shown(), "and shows the menu");
    check(screen.draw() == 0, "which is only drawn again when it changes");
    screen.save(PICTURES "/menu.png");
    chord(two, 0); pads.poll();
    one.axis(SDL_CONTROLLER_AXIS_LEFTX, 30000); one.axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767); one.button(SDL_CONTROLLER_BUTTON_X, 1); pads.poll();
    check(quiet(), "the other player's buttons, sticks and triggers don't reach the game either");
    one.axis(SDL_CONTROLLER_AXIS_LEFTX, 0); one.axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768); one.button(SDL_CONTROLLER_BUTTON_X, 0); pads.poll();
    check(tap(one, SDL_CONTROLLER_BUTTON_DPAD_DOWN), "moving down is kept from the game");
    check(window.action() == 0, "moving does nothing yet");
    one.button(SDL_CONTROLLER_BUTTON_A, 1); pads.poll();
    check(quiet(), "picking is kept from the game");
    screen.draw();
    check(!screen.shown() && window.action() == M7_LOCAL_STATS && window.action() == 0, "the second row shows the stats, once");
    pads.poll();
    check(quiet(), "a button still held after the menu closes stays hidden");
    one.button(SDL_CONTROLLER_BUTTON_B, 1); pads.poll();
    check(pads.out[0].state.buttons == 0x2000, "while a new one gets through");
    one.button(SDL_CONTROLLER_BUTTON_A, 0); one.button(SDL_CONTROLLER_BUTTON_B, 0); pads.poll();
    one.button(SDL_CONTROLLER_BUTTON_A, 1); pads.poll();
    check(pads.out[0].state.buttons == 0x1000, "and so does the same one, pressed again");
    one.button(SDL_CONTROLLER_BUTTON_A, 0); pads.poll();
    chord(one, 1); pads.poll(); chord(one, 0); pads.poll(); screen.draw();
    check(screen.shown() && tap(one, SDL_CONTROLLER_BUTTON_B) && !screen.shown() && window.action() == 0, "B closes it and does nothing else");
    // Holding the stick repeats
    chord(one, 1); pads.poll(); chord(one, 0); pads.poll();
    one.axis(SDL_CONTROLLER_AXIS_LEFTY, 32767);
    for (const Uint64 end = SDL_GetTicks64() + 460; SDL_GetTicks64() < end; SDL_Delay(5)) pads.poll();
    one.axis(SDL_CONTROLLER_AXIS_LEFTY, 0); pads.poll();
    one.button(SDL_CONTROLLER_BUTTON_A, 1); pads.poll(); one.button(SDL_CONTROLLER_BUTTON_A, 0); pads.poll(); screen.draw();
    check(window.action() == M7_LOCAL_FULLSCREEN, "holding the stick moves twice in half a second");

    // With the keyboard
    check(window.key(4) == M7_DESKTOP_DEFAULT && window.key(18) == M7_DESKTOP_DEFAULT && window.key(18, 7) == M7_DESKTOP_DEFAULT, "ordinary keys, O included, go to the game");
    check(window.key(18, 6) == 0, "Ctrl+Alt+O is the menu's");
    screen.draw();
    check(screen.shown(), "and opens it");
    screen.save(PICTURES "/menu-keyboard.png");
    check(window.key(4) == 0 && window.send(M7_MOUSE_MOVE, 0, 0, 5, 5) == 0, "other keys and the mouse stay in the menu");
    window.key(82); // up from the first row goes to the last
    pads.poll();
    check(quiet(), "still nothing for the game");
    window.key(40); screen.draw();
    check(window.action() == M7_LOCAL_DISCONNECT, "the last row disconnects");
    pads.poll();
    check((pads.out[0].state.buttons & CHORD) == CHORD, "also through the controller, for when the window has no focus");
  }
  {
    Plugin pads(reinterpret_cast<const M7PadSourceV2 *>(get("controller-source/1")), {{"steam", "false"}});
    check(pads.poll() == 0, "a new stream doesn't start by disconnecting");
    Screen screen(reinterpret_cast<const M7DrawMediaV1 *>(get("video-draw/1")));
    screen.open();
    Window window(reinterpret_cast<const M7MapperV1 *>(get("desktop-input/1")), screen);
    // With the mouse
    auto rowY = [&](int row) { return int((screen.out.area[1] + screen.out.area[3] * (28 + 42 + 52 * (row + 0.5f)) / (28 * 2 + 42 + 46 + 52 * 7)) * H); };
    window.key(18, 6); screen.draw();
    check(window.send(M7_MOUSE_MOVE, 0, 0, 960, rowY(3), M7_ABSOLUTE_POINTER) == 0 && screen.draw() == 1, "the pointer picks a row");
    window.send(M7_MOUSE_DOWN, 1, 0, 960, rowY(3), M7_ABSOLUTE_POINTER); screen.draw();
    check(!screen.shown() && window.action() == M7_LOCAL_MINIMIZE, "a click uses it");
    check(window.send(M7_MOUSE_UP, 1, 0, 960, rowY(3), M7_ABSOLUTE_POINTER | M7_INPUT_LAYER) == 0, "the end of that click stays in the menu");
    window.key(18, 6); screen.draw();
    window.send(M7_MOUSE_MOVE, 0, 0, 0, 0, 0, 30); window.send(M7_MOUSE_MOVE, 0, 0, 0, 0, 0, 30); window.send(M7_MOUSE_DOWN, 1); screen.draw();
    check(window.action() == M7_LOCAL_STATS, "without a pointer, pushing the mouse moves the selection");
    window.key(18, 6); screen.draw(); window.key(82); window.key(82); window.key(40); screen.draw();
    check(pads.poll() == 1 && pads.out[0].state.buttons == GUIDE, "presses Guide");
    SDL_Delay(130);
    check(pads.poll() == 0, "and lets go of it");
    window.key(18, 6); screen.draw(); window.key(18, 6); screen.draw();
    check(!screen.shown(), "the same keys close it");
    std::printf("the slowest drawing call took %.2f ms\n", screen.slowest);
    screen.close();
    check(window.key(18, 6) == M7_DESKTOP_DEFAULT, "without a picture the keys go to the game");
  }
  SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
  return finish("menu");
}
