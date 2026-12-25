#pragma once
// Only for tests: a screen that a drawing plugin can draw on the way it does in
// Tsuki. On Linux it follows the guess in draw_linux.h, so build with it turned on.
#include <SDL.h>
#include <cstdint>
#include <vector>
#include "check.h"
#ifdef _WIN32
#include <d3d11.h>
#include "draw_provider.h"
#else
#include "draw_linux.h"
#endif

class TestScreen {
public:
  const int W, H;
#ifdef _WIN32
  TestScreen(int w, int h) : W(w), H(h) {
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context))) return;
    D3D11_TEXTURE2D_DESC d{}; d.Width = UINT(W); d.Height = UINT(H); d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_RENDER_TARGET;
    device->CreateTexture2D(&d, nullptr, &surface); device->CreateRenderTargetView(surface, nullptr, &target);
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    device->CreateTexture2D(&d, nullptr, &copy);
  }
  ~TestScreen() {
    if (copy) copy->Release();
    if (target) target->Release();
    if (surface) surface->Release();
    if (context) context->Release();
    if (device) check(device->Release() == 0, "leaves nothing behind on the graphics card");
  }
  bool ready() const { return copy && target; }
  void lend(M7DrawOpenV1 &info) { info.base.size = sizeof(info); info.device = device; info.backend = M7_DRAW_D3D11; }
  void lend(M7DrawFrameV1 &f) {
    f.size = sizeof(f); f.width = uint32_t(W); f.height = uint32_t(H); f.context = context; f.target = target;
    context->ClearState();
    context->OMSetRenderTargets(1, &target, nullptr);
    const D3D11_VIEWPORT port{0, 0, float(W), float(H), 0, 1};
    context->RSSetViewports(1, &port);
  }
  std::vector<uint32_t> read() { // like Canvas::pixels()
    std::vector<uint32_t> all(size_t(W) * H);
    context->CopyResource(copy, surface);
    D3D11_MAPPED_SUBRESOURCE map;
    if (FAILED(context->Map(copy, 0, D3D11_MAP_READ, 0, &map))) return all;
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
      const uint32_t c = reinterpret_cast<const uint32_t *>(static_cast<const uint8_t *>(map.pData) + UINT(y) * map.RowPitch)[x];
      all[size_t(y) * W + x] = (c & 0xff00ff00) | (c & 255) << 16 | (c >> 16 & 255);
    }
    context->Unmap(copy, 0);
    return all;
  }

private:
  ID3D11Device *device = nullptr;
  ID3D11DeviceContext *context = nullptr;
  ID3D11Texture2D *surface = nullptr, *copy = nullptr;
  ID3D11RenderTargetView *target = nullptr;
#else
  TestScreen(int w, int h) : W(w), H(h) {
    back = SDL_CreateRGBSurfaceWithFormat(0, 16, 16, 32, SDL_PIXELFORMAT_ARGB8888);
    renderer = back ? SDL_CreateSoftwareRenderer(back) : nullptr;
    target = renderer ? SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, W, H) : nullptr;
    if (target) { SDL_SetRenderTarget(renderer, target); SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0); SDL_RenderClear(renderer); }
  }
  ~TestScreen() {
    if (target) SDL_DestroyTexture(target);
    if (renderer) SDL_DestroyRenderer(renderer);
    if (back) SDL_FreeSurface(back);
  }
  bool ready() const { return target; }
  void lend(M7DrawOpenV1 &info) { info.base.size = sizeof(info); info.device = renderer; info.backend = M7_DRAW_SDL; }
  void lend(M7DrawFrameV1 &f) {
    f.size = sizeof(f); f.width = uint32_t(W); f.height = uint32_t(H); f.context = renderer; f.target = target;
    SDL_SetRenderTarget(renderer, target);
  }
  std::vector<uint32_t> read() {
    std::vector<uint32_t> all(size_t(W) * H);
    SDL_SetRenderTarget(renderer, target);
    SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_ARGB8888, all.data(), W * 4);
    return all;
  }

private:
  SDL_Surface *back = nullptr;
  SDL_Renderer *renderer = nullptr;
  SDL_Texture *target = nullptr;
#endif
public:
  TestScreen(const TestScreen &) = delete;
};
inline double testMs() { return double(SDL_GetPerformanceCounter()) * 1000 / double(SDL_GetPerformanceFrequency()); }
