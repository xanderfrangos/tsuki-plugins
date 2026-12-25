// Upscaling, downscaling, debanding, dithering and grain for Tsuki on Windows.
//
// Tsuki hands a picture effect the frame after scaling, which is too late for an
// upscaler. So this is two plugins in one library, which Tsuki calls in turn on
// the presenter thread:
//   video-filter/1 sees every decoded frame. It changes nothing, and copies the
//                  frame straight into memory the GPU reads.
//   video-draw/1   draws the whole picture from that copy, over Tsuki's.
// When there is nothing to do, it leaves Tsuki's picture alone.
#include <d3d11.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <atomic>
#include "draw_provider.h"
#include "ls1.h"
#include "recipe.h"
#include "shaders.h"

using Microsoft::WRL::ComPtr;

namespace {
LiveSettings live{"core.video-draw.xanderfrangos.scaler"};
// For the in-stream menu, which only offers what applies to this stream
enum { SCALER_LARGER = 1, SCALER_SMALLER = 2, SCALER_HDR = 4, SCALER_HAS_LS1 = 8 };
std::atomic<uint32_t> state{0};

struct Image {
  ComPtr<ID3D11Texture2D> texture;
  ComPtr<ID3D11ShaderResourceView> view;
  ComPtr<ID3D11RenderTargetView> target;
  ComPtr<ID3D11UnorderedAccessView> storage;
  UINT width = 0, height = 0;
  DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;

  bool size(ID3D11Device *device, UINT w, UINT h, DXGI_FORMAT f, UINT bind, const void *pixels = nullptr, UINT pitch = 0) {
    if (!pixels && texture && w == width && h == height && f == format) return true;
    *this = {};
    D3D11_TEXTURE2D_DESC d{};
    d.Width = w; d.Height = h; d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1; d.Format = f;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE | bind;
    if (pixels) d.Usage = D3D11_USAGE_IMMUTABLE;
    const D3D11_SUBRESOURCE_DATA data{pixels, pitch, 0};
    if (FAILED(device->CreateTexture2D(&d, pixels ? &data : nullptr, &texture)) ||
        FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, &view)) ||
        ((bind & D3D11_BIND_RENDER_TARGET) && FAILED(device->CreateRenderTargetView(texture.Get(), nullptr, &target))) ||
        ((bind & D3D11_BIND_UNORDERED_ACCESS) && FAILED(device->CreateUnorderedAccessView(texture.Get(), nullptr, &storage)))) {
      *this = {};
      return false;
    }
    width = w; height = h; format = f;
    return true;
  }
};

// One decoded frame in GPU upload memory
struct Frame {
  ComPtr<ID3D11Texture2D> texture[3];
  ComPtr<ID3D11ShaderResourceView> view[3];
  uint32_t sequence = 0, rtp = 0;
  bool ready = false, hdr = false, full = false;
};

// The screen the stream is on, as far as Windows says
struct Display { int bits = 0; float peakNits = 0; };
Display displayOf(ID3D11Device *device, UINT width, UINT height) {
  struct Search { LONG width, height; HMONITOR monitor; } search{LONG(width), LONG(height), nullptr};
  EnumWindows([](HWND window, LPARAM context) -> BOOL {
    auto &s = *reinterpret_cast<Search *>(context);
    DWORD process = 0;
    RECT r{};
    GetWindowThreadProcessId(window, &process);
    if (process != GetCurrentProcessId() || !IsWindowVisible(window) || !GetClientRect(window, &r) ||
        r.right != s.width || r.bottom != s.height) return TRUE;
    s.monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONULL);
    return s.monitor == nullptr;
  }, reinterpret_cast<LPARAM>(&search));
  ComPtr<IDXGIDevice> dxgi;
  ComPtr<IDXGIAdapter> own;
  ComPtr<IDXGIFactory1> factory;
  if (!search.monitor || FAILED(device->QueryInterface(IID_PPV_ARGS(&dxgi))) || FAILED(dxgi->GetAdapter(&own)) ||
      FAILED(own->GetParent(IID_PPV_ARGS(&factory)))) return {};
  ComPtr<IDXGIAdapter1> adapter;
  for (UINT a = 0; factory->EnumAdapters1(a, adapter.ReleaseAndGetAddressOf()) == S_OK; ++a) {
    ComPtr<IDXGIOutput> output;
    for (UINT i = 0; adapter->EnumOutputs(i, output.ReleaseAndGetAddressOf()) == S_OK; ++i) {
      ComPtr<IDXGIOutput6> six;
      DXGI_OUTPUT_DESC1 d{};
      if (SUCCEEDED(output.As(&six)) && SUCCEEDED(six->GetDesc1(&d)) && d.Monitor == search.monitor)
        return {int(d.BitsPerColor), d.MaxLuminance};
    }
  }
  return {};
}

class Scaler {
public:
  bool open(const M7DrawOpenV1 &o) {
    device = static_cast<ID3D11Device *>(o.device);
    device->GetImmediateContext(&context);
    live.load(o.base.settings);
    width = o.base.width; height = o.base.height;
    ten = (o.base.format & M7_FORMAT_TEN_BIT) != 0;
    full444 = (o.base.format & M7_FORMAT_444) != 0;
    // H.264, HEVC and AV1 put chroma samples on the left, PyroWave in the middle.
    leftChroma = !full444 && !(o.base.format & 0xf0000);

    const D3D11_SAMPLER_DESC s = [] { D3D11_SAMPLER_DESC d{}; d.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
      d.AddressU = d.AddressV = d.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; d.MaxAnisotropy = 1;
      d.ComparisonFunc = D3D11_COMPARISON_NEVER; d.MaxLOD = D3D11_FLOAT32_MAX; return d; }();
    if (FAILED(device->CreateSamplerState(&s, &sampler)) ||
        FAILED(device->CreateVertexShader(shader_vertex.code, shader_vertex.size, nullptr, &vertex))) return false;
    bool ok = true;
    for (auto &b : constants) ok = ok && buffer(b, 96);
    ok = ok && buffer(ls1Constants, 48) && follow();
    if (!ok) std::fprintf(stderr, "[scaler] could not set up the GPU, so it stays off\n");
    hasLs1 = ls1Ready || !Ls1::find().empty();
    return ok;
  }
  ~Scaler() { live.stop(); state = 0; }
  bool stale() const { return seen != live.version(); }

  // Called with each decoded frame, before Tsuki draws it.
  void keep(const uint8_t *yuv, size_t bytes, const M7FrameMeta &m) {
    const UINT cw = full444 ? width : (width + 1) / 2, ch = full444 ? height : (height + 1) / 2, sample = ten ? 2 : 1;
    if (bytes != (size_t(width) * height + 2 * size_t(cw) * ch) * sample) return;
    // Never the frame on screen, which Tsuki may ask for again.
    next = (next + 1) % 3;
    if (next == shown) next = (next + 1) % 3;
    Frame &f = frames[next];
    f.ready = false;
    for (int i = 0; i < 3; ++i) {
      const UINT w = i ? cw : width, h = i ? ch : height;
      if (!f.texture[i] && !plane(f, i, w, h)) return;
      D3D11_MAPPED_SUBRESOURCE to;
      if (FAILED(context->Map(f.texture[i].Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &to))) return;
      const size_t row = size_t(w) * sample;
      if (to.RowPitch == row) std::memcpy(to.pData, yuv, row * h);
      else for (UINT y = 0; y < h; ++y) std::memcpy(static_cast<uint8_t *>(to.pData) + size_t(y) * to.RowPitch, yuv + y * row, row);
      context->Unmap(f.texture[i].Get(), 0);
      yuv += row * h;
    }
    f.sequence = m.tags[0]; f.rtp = m.tags[1];
    f.full = (m.tags[2] & 2) != 0; f.hdr = m.tags[3] != 0;
    f.ready = true;
  }

  int32_t draw(const M7DrawFrameV1 &d) {
    if (stale() && !follow()) return -1;
    int which = -1;
    if (m7_generated(d.frame)) which = shown; // Tsuki repeats the last picture
    else for (int i = 0; i < 3; ++i)
      if (frames[i].ready && frames[i].sequence == d.frame->tags[0] && frames[i].rtp == d.frame->tags[1]) which = i;
    if (which < 0 || !frames[which].ready) return 0;
    const Frame &f = frames[which];
    shown = which;
    // An HDR stream on an SDR screen needs Tsuki's tone mapping.
    if (f.hdr != (d.colour == M7_COLOUR_PQ_BT2020)) return 0;

    const float *to = d.picture.destination;
    const Area area{int(std::lround(to[0] * d.width)), int(std::lround(to[1] * d.height)),
                    int(std::lround(to[2] * d.width)), int(std::lround(to[3] * d.height))};
    if (area.w < 1 || area.h < 1) return 0;
    const Work work = choose(settings, stream(), area, f.hdr, ls1Ready);
    const Up up = work.up;
    const Down reduce = work.down;
    state = (work.larger ? SCALER_LARGER : 0) | (work.smaller ? SCALER_SMALLER : 0) | (f.hdr ? SCALER_HDR : 0) | (hasLs1 ? SCALER_HAS_LS1 : 0);
    if (work.nothing) { upscaling = nullptr; note(d, area, "nothing to do", f.hdr); return 0; }

    upscaling = up == Up::Fsr1 ? "FSR1" : up == Up::Mako ? "MAKO" : up == Up::Ls1 ? "LS1" : nullptr;
    refreshLevels(d);
    prepare(f);
    auto *target = static_cast<ID3D11RenderTargetView *>(d.target);
    const FLOAT black[4] = {0, 0, 0, 1};
    context->ClearRenderTargetView(target, black);
    ID3D11ShaderResourceView *planes[3] = {f.view[0].Get(), f.view[1].Get(), f.view[2].Get()};
    if (up == Up::Off && reduce == Down::Off) {
      note(d, area, "effects only", f.hdr);
      pass(dithers() ? convertDither : convert, target, area, planes, 3);
      return 1;
    }
    // Everything else starts from the whole frame as RGB, before any rounding.
    if (!rgb.size(device.Get(), width, height, DXGI_FORMAT_R16G16B16A16_UNORM, D3D11_BIND_RENDER_TARGET)) return -1;
    pass(convert, rgb.target.Get(), {0, 0, int(width), int(height)}, planes, 3);
    bool ok = false;
    switch (up) {
      case Up::Fsr1: note(d, area, "FSR1", f.hdr); ok = drawFsr1(target, area, f.hdr); break;
      case Up::Mako: note(d, area, "MAKO", f.hdr); ok = drawMako(target, area); break;
      case Up::Ls1: note(d, area, "LS1", f.hdr); ok = drawLs1(target, area); break;
      case Up::Off:
        note(d, area, reduce == Down::Bicubic ? "Bicubic" : reduce == Down::Mitchell ? "Mitchell" : "Lanczos", f.hdr);
        ok = drawDown(target, area, reduce, f.hdr);
    }
    return ok ? 1 : -1;
  }

private:
  // Takes over the settings and prepares the shaders they need.
  bool follow() {
    const Settings was = settings;
    const bool first = !seen;
    seen = live.version();
    settings = Settings::read(live);
    const bool deband = settings.deband != 0, edges = first || dithers() != (was.dither != Dither::Off);
    bool ok = true;
    if (first || deband != (was.deband != 0))
      ok = pixel(deband ? shader_convert_deband : shader_convert, convert) && pixel(deband ? shader_convert_deband_dither : shader_convert_dither, convertDither);
    if (settings.up == Up::Fsr1 && (edges || !rcas))
      ok = ok && pixel(shader_fsr1_easu, easu) && pixel(shader_fsr1_easu_pq, easuPq) &&
           pixel(dithers() ? shader_fsr1_rcas_dither : shader_fsr1_rcas, rcas) &&
           pixel(dithers() ? shader_fsr1_rcas_pq_dither : shader_fsr1_rcas_pq, rcasPq);
    else if (edges) rcas.Reset();
    if (settings.up == Up::Mako && (edges || !mako)) ok = ok && pixel(dithers() ? shader_mako_scaler_dither : shader_mako_scaler, mako);
    else if (edges) mako.Reset();
    if (settings.up == Up::Ls1) {
      // Not finding LS1 is no reason to refuse the stream. Tsuki scales instead.
      const int variant = settings.ls1Sharpness / 25;
      if (variant != ls1Variant) { ls1Ready = Ls1::load(device.Get(), variant, ls1); ls1Variant = variant; }
      if (edges || !copy) ok = ok && pixel(dithers() ? shader_upscale_copy_dither : shader_upscale_copy, copy);
    } else if (edges) copy.Reset();
    if (settings.down != Down::Off) {
      if (edges || !downLast) ok = ok && pixel(shader_downscale, down) && pixel(dithers() ? shader_downscale_dither : shader_downscale, downLast);
    } else if (edges) downLast.Reset();
    if (settings.down != was.down) across = along = {}; // other weights
    if (dithers() && !bayer.texture) ok = ok && thresholds();
    return ok;
  }
  bool dithers() const { return settings.dithers(); }
  Stream stream() const { return {width, height, ten, leftChroma}; }
  bool pixel(const Shader &s, ComPtr<ID3D11PixelShader> &out) { return SUCCEEDED(device->CreatePixelShader(s.code, s.size, nullptr, out.ReleaseAndGetAddressOf())); }
  bool buffer(ComPtr<ID3D11Buffer> &out, UINT bytes) {
    D3D11_BUFFER_DESC d{};
    d.ByteWidth = bytes; d.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    return SUCCEEDED(device->CreateBuffer(&d, nullptr, &out));
  }
  template <class T> void set(const ComPtr<ID3D11Buffer> &b, const T &value) {
    uint8_t bytes[96] = {};
    static_assert(sizeof(T) <= sizeof(bytes));
    std::memcpy(bytes, &value, sizeof(T));
    context->UpdateSubresource(b.Get(), 0, nullptr, bytes, 0, 0);
  }
  bool plane(Frame &f, int i, UINT w, UINT h) {
    D3D11_TEXTURE2D_DESC d{};
    d.Width = w; d.Height = h; d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1;
    d.Format = ten ? DXGI_FORMAT_R16_UNORM : DXGI_FORMAT_R8_UNORM;
    d.Usage = D3D11_USAGE_DYNAMIC; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (SUCCEEDED(device->CreateTexture2D(&d, nullptr, &f.texture[i])) &&
        SUCCEEDED(device->CreateShaderResourceView(f.texture[i].Get(), nullptr, &f.view[i]))) return true;
    f.texture[i].Reset();
    return false;
  }
  // The dithering pattern, and blue noise for the grain whatever the pattern is
  bool thresholds() {
    return blueNoise.size(device.Get(), 64, 64, DXGI_FORMAT_R32_FLOAT, 0, blueNoisePattern().data(), 256) &&
           bayer.size(device.Get(), 8, 8, DXGI_FORMAT_R32_FLOAT, 0, orderedPattern().data(), 32);
  }
  // Dither to what the screen shows, which can be less than the window holds.
  void refreshLevels(const M7DrawFrameV1 &d) {
    if (levels && d.epoch == epoch && d.width == lastWidth && d.height == lastHeight) return;
    if (!levels || d.width != lastWidth || d.height != lastHeight || d.now_us - checkedUs > 5000000) {
      display = displayOf(device.Get(), d.width, d.height);
      checkedUs = d.now_us;
    }
    epoch = d.epoch; lastWidth = d.width; lastHeight = d.height;
    const int target = ten ? 10 : 8, bits = d.colour == M7_COLOUR_SRGB && display.bits >= 6 ? std::min(display.bits, target) : target;
    levels = float((1 << bits) - 1);
  }
  void prepare(const Frame &f) {
    const ConvertConstants c(stream(), f.hdr, f.full, levels);
    if (settings.temporal && (phase += PhaseStep) >= 1) phase -= 1;
    set(constants[0], c);
    set(constants[1], DitherConstants(settings, f.hdr, display.peakNits, phase));
    set(constants[3], DebandConstants(settings, c, f.hdr, frameIndex++));

    ID3D11Buffer *all[4] = {constants[0].Get(), constants[1].Get(), constants[2].Get(), constants[3].Get()};
    ID3D11ShaderResourceView *patterns[2] = {settings.dither == Dither::Ordered ? bayer.view.Get() : blueNoise.view.Get(), blueNoise.view.Get()};
    context->PSSetConstantBuffers(0, 4, all);
    context->PSSetSamplers(0, 1, sampler.GetAddressOf());
    context->PSSetShaderResources(3, 2, patterns);
    context->VSSetShader(vertex.Get(), nullptr, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  }
  void pass(const ComPtr<ID3D11PixelShader> &shader, ID3D11RenderTargetView *target, const Area &a,
            ID3D11ShaderResourceView *const *inputs, UINT count) {
    ID3D11ShaderResourceView *none[3] = {};
    const D3D11_VIEWPORT v{float(a.x), float(a.y), float(a.w), float(a.h), 0, 1};
    context->PSSetShaderResources(0, 3, none); // one of them may be this pass's target
    context->OMSetRenderTargets(1, &target, nullptr);
    context->RSSetViewports(1, &v);
    context->PSSetShaderResources(0, count, inputs);
    context->PSSetShader(shader.Get(), nullptr, 0);
    context->Draw(3, 0);
  }
  void pass(const ComPtr<ID3D11PixelShader> &shader, ID3D11RenderTargetView *target, const Area &a, const Image &one, const Image *two = nullptr) {
    ID3D11ShaderResourceView *inputs[2] = {one.view.Get(), two ? two->view.Get() : nullptr};
    pass(shader, target, a, inputs, 2);
  }

  bool drawFsr1(ID3D11RenderTargetView *target, const Area &a, bool hdr) {
    if (!middle.size(device.Get(), a.w, a.h, DXGI_FORMAT_R16G16B16A16_UNORM, D3D11_BIND_RENDER_TARGET)) return false;
    set(constants[2], Fsr1Constants(stream(), a, settings.fsr1Sharpness, levels));
    pass(hdr ? easuPq : easu, middle.target.Get(), {0, 0, a.w, a.h}, rgb);
    pass(hdr ? rcasPq : rcas, target, a, middle);
    return true;
  }
  bool drawMako(ID3D11RenderTargetView *target, const Area &a) {
    set(constants[2], MakoConstants(stream(), a, settings.makoSharpness, levels));
    pass(mako, target, a, rgb);
    return true;
  }
  bool drawLs1(ID3D11RenderTargetView *target, const Area &a) {
    const UINT storage = D3D11_BIND_UNORDERED_ACCESS;
    if (!first.size(device.Get(), width, height, DXGI_FORMAT_R8G8B8A8_UNORM, storage) ||
        !second.size(device.Get(), width, height, DXGI_FORMAT_R8G8B8A8_UNORM, storage) ||
        !feature.size(device.Get(), width * 2, height * 2, DXGI_FORMAT_R8_SNORM, storage) ||
        !result.size(device.Get(), a.w, a.h, DXGI_FORMAT_R16G16B16A16_FLOAT, storage)) return false;
    const uint32_t size[12] = {width, height, width, height, 0, 0, 0, 0, uint32_t(a.w), uint32_t(a.h), 0, 0};
    context->UpdateSubresource(ls1Constants.Get(), 0, nullptr, size, 0, 0);
    context->OMSetRenderTargets(0, nullptr, nullptr);
    context->CSSetConstantBuffers(0, 1, ls1Constants.GetAddressOf());
    context->CSSetSamplers(0, 1, sampler.GetAddressOf());
    const struct { const Image *in, *also, *out; UINT w, h; } stages[4] = {
      {&rgb, nullptr, &first, width, height}, {&first, nullptr, &second, width, height},
      {&second, nullptr, &feature, width, height}, {&feature, &rgb, &result, UINT(a.w), UINT(a.h)}};
    ID3D11ShaderResourceView *none[2] = {};
    for (int i = 0; i < 4; ++i) {
      const auto &s = stages[i];
      ID3D11ShaderResourceView *in[2] = {s.in->view.Get(), s.also ? s.also->view.Get() : nullptr};
      ID3D11UnorderedAccessView *out = s.out->storage.Get();
      context->CSSetUnorderedAccessViews(0, 1, &out, nullptr);
      context->CSSetShaderResources(0, 2, in);
      context->CSSetShader(ls1[i].Get(), nullptr, 0);
      context->Dispatch((s.w + 15) / 16, (s.h + 15) / 16, 1);
      context->CSSetShaderResources(0, 2, none);
    }
    ID3D11UnorderedAccessView *closed = nullptr;
    context->CSSetUnorderedAccessViews(0, 1, &closed, nullptr);
    set(constants[2], CopyConstants{{a.x, a.y}, levels});
    pass(copy, target, a, result);
    return true;
  }
  // Weights are worked out once per window size, one row per output pixel.
  bool weigh(Down filter, int in, int out, Image &image, int &taps) {
    const int wanted = tapsFor(filter, in, out);
    if (image.texture && taps == wanted && int(image.height) == out) return true;
    taps = wanted;
    return image.size(device.Get(), taps, out, DXGI_FORMAT_R32G32_FLOAT, 0, weights(filter, in, out).data(), taps * 8);
  }
  bool drawDown(ID3D11RenderTargetView *target, const Area &a, Down filter, bool hdr) {
    if (!weigh(filter, width, a.w, across, acrossTaps) || !weigh(filter, height, a.h, along, alongTaps) ||
        !middle.size(device.Get(), a.w, height, hdr ? DXGI_FORMAT_R32G32B32A32_FLOAT : DXGI_FORMAT_R16G16B16A16_FLOAT, D3D11_BIND_RENDER_TARGET)) return false;
    set(constants[2], DownscaleConstants{{0, 0}, 0, transferOf(hdr), levels, acrossTaps});
    pass(down, middle.target.Get(), {0, 0, a.w, int(height)}, rgb, &across);
    set(constants[2], DownscaleConstants{{a.x, a.y}, 1, transferOf(hdr), levels, alongTaps});
    pass(downLast, target, a, middle, &along);
    return true;
  }
  void note(const M7DrawFrameV1 &d, const Area &a, const char *what, bool hdr) {
    if (said == what && saidWidth == a.w && saidHeight == a.h) return;
    said = what; saidWidth = a.w; saidHeight = a.h;
    std::fprintf(stderr, "[scaler] %ux%u to %dx%d in a %ux%u window: %s%s\n", width, height, a.w, a.h, d.width, d.height, what, hdr ? ", HDR" : "");
  }

  ComPtr<ID3D11Device> device;
  ComPtr<ID3D11DeviceContext> context;
  Settings settings;
  UINT width = 0, height = 0;
  bool ten = false, full444 = false, leftChroma = false, ls1Ready = false, hasLs1 = false;
  int ls1Variant = -1;
  uint32_t seen = 0; // which version of the settings this uses
  ComPtr<ID3D11SamplerState> sampler;
  ComPtr<ID3D11VertexShader> vertex;
  ComPtr<ID3D11PixelShader> convert, convertDither, easu, easuPq, rcas, rcasPq, mako, copy, down, downLast;
  Ls1::Shaders ls1;
  ComPtr<ID3D11Buffer> constants[4], ls1Constants;
  Frame frames[3];
  int next = 0, shown = -1;
  Image blueNoise, bayer, rgb, middle, first, second, feature, result, across, along;
  int acrossTaps = 0, alongTaps = 0;
  Display display;
  uint64_t checkedUs = 0;
  uint32_t epoch = 0, lastWidth = 0, lastHeight = 0, frameIndex = 0;
  float levels = 0, phase = 0;
  const char *said = nullptr;
public:
  const char *upscaling = nullptr; // the upscaler in use, for the graphs
private:
  int saidWidth = 0, saidHeight = 0;
};

Scaler *current; // the drawing half's, for the filter half

void *openDraw(const M7OpenV1 *info) {
  const auto *o = reinterpret_cast<const M7DrawOpenV1 *>(info);
  if (info->size < sizeof(*o) || o->backend != M7_DRAW_D3D11) return nullptr;
  try {
    auto *s = new Scaler;
    if (s->open(*o)) return current = s;
    delete s;
  } catch (...) {}
  return nullptr;
}
void closeDraw(void *p) {
  if (current == p) current = nullptr;
  delete static_cast<Scaler *>(p);
}
int32_t effect(void *p, const M7DrawFrameV1 *frame) {
  try { return static_cast<Scaler *>(p)->draw(*frame); } catch (...) { return -1; }
}
void *openFilter(const M7OpenV1 *) { return &current; }
void closeFilter(void *) {}
int32_t filter(void *, uint8_t *yuv, size_t bytes, const M7FrameMeta *meta) {
  if (current) current->keep(yuv, bytes, *meta);
  return 0;
}
}

extern "C" M7_MEDIA_EXPORT const M7MediaV1 *m7_get_provider_v1(const char *contract) {
  static const M7MediaV1 filterTable = [] {
    M7MediaV1 t{};
    t.version = M7_MEDIA_ABI; t.size = sizeof(t); t.id = "core.video-filter.xanderfrangos.scaler"; t.contract = "video-filter/1";
    t.open = openFilter; t.close = closeFilter; t.filter = filter;
    return t;
  }();
  static const M7DrawMediaV1 drawTable = [] {
    M7DrawMediaV1 t{};
    t.base.version = M7_MEDIA_ABI; t.base.size = sizeof(t); t.base.id = "core.video-draw.xanderfrangos.scaler"; t.base.contract = "video-draw/1";
    t.base.open = openDraw; t.base.close = closeDraw; t.effect = effect;
    t.redraw = [](void *p, uint64_t) -> int32_t { return static_cast<Scaler *>(p)->stale(); };
    return t;
  }();
  return !std::strcmp(contract, filterTable.contract) ? &filterTable : !std::strcmp(contract, drawTable.base.contract) ? &drawTable.base : nullptr;
}
TSUKI_LIVE(live)
extern "C" __declspec(dllexport) uint32_t tsuki_scaler_state_v1() { return state; }
// For the graphs plugin, on the presenter thread
extern "C" __declspec(dllexport) const char *tsuki_scaler_active_v1() { return current ? current->upscaling : nullptr; }
