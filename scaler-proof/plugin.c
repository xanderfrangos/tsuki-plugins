// Proof only. One library, two contracts:
//   video-filter/1 keeps the decoded picture (stream size, stream depth) and changes nothing
//   video-draw/1 effect ignores the pre-scaled picture and draws the kept one with the fork's shaders
#define COBJMACROS
#include <d3d11.h>
#include <d3dcompiler.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "draw_provider.h"
#define FORK "../../moonlight-qt-cui/" // run from this folder
#define SHADERS FORK "app/shaders/"
#define T(x) if (FAILED(x)) { fprintf(stderr, "plugin line %d\n", __LINE__); return -1; }
enum { RING = 4 };
static struct { uint8_t *data; size_t cap; uint32_t seq, rtp; int full; } ring[RING]; // both halves run on the presenter thread
static unsigned next_slot; static int latest = -1;
static int width, height, format;

static void *f_open(const M7OpenV1 *i) { width = i->width; height = i->height; format = i->format; for (int k = 0; k < RING; ++k) ring[k].full = 0; next_slot = 0; latest = -1; return ring; }
static void f_close(void *c) { (void)c; }
static int32_t f_filter(void *c, uint8_t *yuv, size_t n, const M7FrameMeta *m) {
  (void)c; int s = next_slot++ % RING;
  if (ring[s].cap < n) { ring[s].data = realloc(ring[s].data, n); ring[s].cap = n; }
  memcpy(ring[s].data, yuv, n); ring[s].seq = m->tags[0]; ring[s].rtp = m->tags[1]; ring[s].full = 1;
  return 0;
}
typedef struct { ID3D11Texture2D *t; ID3D11ShaderResourceView *v; ID3D11RenderTargetView *r; ID3D11UnorderedAccessView *u; UINT w, h; } Img;
typedef struct {
  ID3D11Device *dev; int mode; ID3D11VertexShader *vs; ID3D11PixelShader *conv, *easu, *rcas, *down, *mako, *copy, *copyd; ID3D11ComputeShader *ls1[4]; ID3D11Buffer *lsb; Img la, lb, lf, lo; float grain; int variant; ID3D11SamplerState *samp;
  ID3D11Buffer *b0, *b1, *b2, *b3; Img plane[3], rgb, mid, wx, wy, thr; UINT ow, oh; uint32_t index;
} Fx;
static int img(ID3D11Device *d, Img *i, UINT w, UINT h, DXGI_FORMAT f, int rt, const void *init, UINT pitch) {
  if (i->t && i->w == w && i->h == h) return 0;
  if (i->t) { ID3D11Texture2D_Release(i->t); ID3D11ShaderResourceView_Release(i->v); if (i->r) ID3D11RenderTargetView_Release(i->r); if (i->u) ID3D11UnorderedAccessView_Release(i->u); memset(i, 0, sizeof *i); }
  D3D11_TEXTURE2D_DESC t = {.Width = w, .Height = h, .MipLevels = 1, .ArraySize = 1, .Format = f, .SampleDesc = {1, 0},
    .BindFlags = D3D11_BIND_SHADER_RESOURCE | (rt == 1 ? D3D11_BIND_RENDER_TARGET : rt == 2 ? D3D11_BIND_UNORDERED_ACCESS : 0)};
  D3D11_SUBRESOURCE_DATA s = {init, pitch, 0};
  T(ID3D11Device_CreateTexture2D(d, &t, init ? &s : NULL, &i->t));
  T(ID3D11Device_CreateShaderResourceView(d, (ID3D11Resource *)i->t, NULL, &i->v));
  if (rt == 2) T(ID3D11Device_CreateUnorderedAccessView(d, (ID3D11Resource *)i->t, NULL, &i->u));
  if (rt == 1) T(ID3D11Device_CreateRenderTargetView(d, (ID3D11Resource *)i->t, NULL, &i->r));
  i->w = w; i->h = h; return 0;
}
static ID3D11PixelShader *fxc(ID3D11Device *d, const char *name) {
  char p[300]; snprintf(p, sizeof p, SHADERS "%s", name); FILE *f = fopen(p, "rb"); if (!f) { fprintf(stderr, "no %s\n", p); return NULL; }
  static char b[1 << 20]; size_t n = fread(b, 1, sizeof b, f); fclose(f);
  ID3D11PixelShader *s = NULL; ID3D11Device_CreatePixelShader(d, b, n, NULL, &s); return s;
}
static ID3D11Buffer *cb(ID3D11Device *d, UINT n) {
  D3D11_BUFFER_DESC b = {.ByteWidth = n, .BindFlags = D3D11_BIND_CONSTANT_BUFFER}; ID3D11Buffer *o = NULL; ID3D11Device_CreateBuffer(d, &b, NULL, &o); return o;
}
static void *d_open(const M7OpenV1 *info) {
  const M7DrawOpenV1 *o = (const void *)info;
  if (info->size < sizeof *o || o->backend != M7_DRAW_D3D11) return NULL;
  Fx *x = calloc(1, sizeof *x); x->dev = o->device; x->mode = atoi(m7_setting(info->settings, "mode"));
  static const char vs[] = "struct V{float4 p:SV_POSITION;float2 t:TEXCOORD0;};V main(uint i:SV_VertexID){V v;v.t=float2((i<<1)&2,i&2);v.p=float4(v.t*float2(2,-2)+float2(-1,1),0,1);return v;}";
  ID3DBlob *b = NULL, *e = NULL; D3DCompile(vs, sizeof vs - 1, "vs", NULL, NULL, "main", "vs_5_0", 0, 0, &b, NULL);
  ID3D11Device_CreateVertexShader(x->dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &x->vs);
  const D3D_SHADER_MACRO dith[] = {{"DITHER_OUTPUT", "1"}, {NULL, NULL}}, deband[] = {{"DEBAND_INPUT", "1"}, {"DITHER_OUTPUT", "1"}, {NULL, NULL}}, none[] = {{NULL, NULL}};
  b = NULL; D3DCompileFromFile(L"convert.hlsl", x->mode == 3 ? deband : x->mode == 6 ? dith : none, D3D_COMPILE_STANDARD_FILE_INCLUDE, "main", "ps_5_0", 0, 0, &b, &e);
  if (!b) { fprintf(stderr, "%s\n", e ? (char *)ID3D10Blob_GetBufferPointer(e) : "compile"); return NULL; }
  ID3D11Device_CreatePixelShader(x->dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &x->conv);
  x->easu = fxc(x->dev, "d3d11_fsr1_easu_pixel.fxc"); x->rcas = fxc(x->dev, "d3d11_fsr1_rcas_pixel.fxc"); x->down = fxc(x->dev, "d3d11_downscale_pixel.fxc");
  x->mako = fxc(x->dev, "d3d11_mako_scaler_pixel.fxc"); x->copy = fxc(x->dev, "d3d11_upscale_copy_pixel.fxc"); x->copyd = fxc(x->dev, "d3d11_upscale_copy_dither_pixel.fxc");
  const char *gs = m7_setting(info->settings, "grain"), *va = m7_setting(info->settings, "variant"); x->grain = gs ? atof(gs) : 0; x->variant = va ? atoi(va) : 2;
  if (x->mode == 5) { // LS1: shaders come from the user's own Lossless Scaling, mapped as data and never copied
    HMODULE m = LoadLibraryExW(L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Lossless Scaling\\Lossless.dll", NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!m) { fprintf(stderr, "no Lossless.dll\n"); return NULL; }
    const int id[4] = {147 + x->variant * 3, 148 + x->variant * 3, 149 + x->variant * 3, 146};
    for (int k = 0; k < 4; ++k) { HRSRC q = FindResourceW(m, MAKEINTRESOURCEW(id[k]), MAKEINTRESOURCEW(10)); HGLOBAL g = q ? LoadResource(m, q) : NULL; const void *dx = g ? LockResource(g) : NULL;
      if (!dx || memcmp(dx, "DXBC", 4) || FAILED(ID3D11Device_CreateComputeShader(x->dev, dx, SizeofResource(m, q), NULL, &x->ls1[k]))) { fprintf(stderr, "LS1 shader %d failed\n", id[k]); return NULL; } }
    FreeLibrary(m); x->lsb = cb(x->dev, 48);
  }
  D3D11_SAMPLER_DESC s = {.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR, .AddressU = 3, .AddressV = 3, .AddressW = 3, .MaxAnisotropy = 1, .ComparisonFunc = 1, .MaxLOD = 1e9f};
  ID3D11Device_CreateSamplerState(x->dev, &s, &x->samp);
  x->b0 = cb(x->dev, 32); x->b1 = cb(x->dev, 32); x->b2 = cb(x->dev, 96); x->b3 = cb(x->dev, 48);
  float bayer[64]; // ordered thresholds, half a step centred
  for (int i = 0; i < 64; ++i) { int a = i % 8, c = i / 8, v = 0; for (int k = 0; k < 3; ++k) v |= (((a ^ c) >> k & 1) << (5 - 2 * k)) | ((c >> k & 1) << (4 - 2 * k)); bayer[i] = (v + .5f) / 64; }
  if (x->mode == 6) { // the fork's own blue noise source
    char full[MAX_PATH]; GetFullPathNameA(FORK "libs/windows/lib/x64/libplacebo-387.dll", sizeof full, full, NULL);
    HMODULE pl = LoadLibraryExA(full, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    void (*gen)(float *, int) = pl ? (void (*)(float *, int))(void *)GetProcAddress(pl, "pl_generate_blue_noise") : NULL;
    if (!gen) { fprintf(stderr, "no libplacebo blue noise (%lu)\n", GetLastError()); return NULL; }
    static float n[64 * 64]; gen(n, 64); for (int i = 0; i < 4096; ++i) n[i] += .5f / 4096;
    if (img(x->dev, &x->thr, 64, 64, DXGI_FORMAT_R32_FLOAT, 0, n, 256)) return NULL;
  } else if (img(x->dev, &x->thr, 8, 8, DXGI_FORMAT_R32_FLOAT, 0, bayer, 32)) return NULL;
  return x->vs && x->conv && x->easu && x->rcas && x->down ? x : NULL;
}
static void d_close(void *c) { free(c); } // proof: the process ends right after
static double lz(double v) { v = fabs(v); if (v < 1e-9) return 1; if (v >= 3) return 0; double p = 3.14159265358979 * v; return 3 * sin(p) * sin(p / 3) / (p * p); }
static int taps_for(int in, int out) { return (int)ceil(6.0 * in / out) + 1; }
static int weights(Fx *x, Img *i, int in, int out) { // Lanczos3
  int n = taps_for(in, out); float *w = calloc((size_t)n * out * 2, sizeof(float)); double r = (double)in / out;
  for (int o = 0; o < out; ++o) { double c = (o + .5) * r - .5, sum = 0; int first = (int)ceil(c - 3 * r);
    for (int k = 0; k < n; ++k) sum += lz((first + k - c) / r);
    for (int k = 0; k < n; ++k) { int s = first + k; w[(o * n + k) * 2] = (float)(lz((s - c) / r) / sum); w[(o * n + k) * 2 + 1] = (float)(s < 0 ? 0 : s >= in ? in - 1 : s); } }
  int e = img(x->dev, i, n, out, DXGI_FORMAT_R32G32_FLOAT, 0, w, n * 8); free(w); return e;
}
static void pass(ID3D11DeviceContext *c, ID3D11PixelShader *p, ID3D11RenderTargetView *t, float x, float y, float w, float h, ID3D11ShaderResourceView *a, ID3D11ShaderResourceView *b) {
  ID3D11ShaderResourceView *none[3] = {0}, *in[2] = {a, b}; D3D11_VIEWPORT v = {x, y, w, h, 0, 1};
  ID3D11DeviceContext_PSSetShaderResources(c, 0, 3, none); ID3D11DeviceContext_OMSetRenderTargets(c, 1, &t, NULL);
  ID3D11DeviceContext_RSSetViewports(c, 1, &v); ID3D11DeviceContext_PSSetShaderResources(c, 0, 2, in);
  ID3D11DeviceContext_PSSetShader(c, p, NULL, 0); ID3D11DeviceContext_Draw(c, 3, 0);
}
static int32_t effect(void *cx, const M7DrawFrameV1 *f) {
  Fx *x = cx; ID3D11DeviceContext *c = f->context; int s = -1;
  if (m7_generated(f->frame)) s = latest;
  else for (int i = 0; i < RING; ++i) if (ring[i].full && ring[i].seq == f->frame->tags[0] && ring[i].rtp == f->frame->tags[1]) s = i;
  if (s < 0) return 0;
  latest = s;
  const int ten = !!(format & M7_FORMAT_TEN_BIT), bps = ten ? 2 : 1; const uint8_t *p = ring[s].data;
  for (int i = 0; i < 3; ++i) { UINT w = i ? (width + 1) / 2 : width, h = i ? (height + 1) / 2 : height;
    if (img(x->dev, &x->plane[i], w, h, ten ? DXGI_FORMAT_R16_UNORM : DXGI_FORMAT_R8_UNORM, 0, NULL, 0)) return -1;
    ID3D11DeviceContext_UpdateSubresource(c, (ID3D11Resource *)x->plane[i].t, 0, NULL, p, w * bps, 0); p += (size_t)w * h * bps; }
  const float *d = f->picture.destination; const int dx = lroundf(d[0] * f->width), dy = lroundf(d[1] * f->height), ow = lroundf(d[2] * f->width), oh = lroundf(d[3] * f->height);
  const float b0[8] = {ten ? 65535.f / 1023 : 1, ten ? 64.f / 1023 : 16.f / 255, ten ? 876.f / 1023 : 219.f / 255, ten ? 896.f / 1023 : 224.f / 255, ten ? 1023 : 255, ten ? 512.f / 1023 : 128.f / 255};
  ID3D11DeviceContext_UpdateSubresource(c, (ID3D11Resource *)x->b0, 0, NULL, b0, 0, 0);
  const float b1[8] = {0, x->grain, x->grain > 2 ? 2.f : x->grain > 1 ? 1.f : x->grain, 35.f / 255}; ID3D11DeviceContext_UpdateSubresource(c, (ID3D11Resource *)x->b1, 0, NULL, b1, 0, 0);
  struct { float neutral[3]; uint32_t it; float max[2], radius, thr, grain; uint32_t idx; float pad[2]; } b3 = {{16.f/255, .5f, .5f}, 3, {1, 1}, 16, .005f, .002f, x->index++, {0}};
  ID3D11DeviceContext_UpdateSubresource(c, (ID3D11Resource *)x->b3, 0, NULL, &b3, 0, 0);
  ID3D11Buffer *cbs[4] = {x->b0, x->b1, x->b2, x->b3}; ID3D11DeviceContext_PSSetConstantBuffers(c, 0, 4, cbs);
  ID3D11DeviceContext_IASetPrimitiveTopology(c, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); ID3D11DeviceContext_VSSetShader(c, x->vs, NULL, 0);
  ID3D11DeviceContext_PSSetSamplers(c, 0, 1, &x->samp); ID3D11ShaderResourceView *noise[2] = {x->thr.v, x->thr.v}; ID3D11DeviceContext_PSSetShaderResources(c, 3, 2, noise);
  const FLOAT black[4] = {0, 0, 0, 1}; ID3D11DeviceContext_ClearRenderTargetView(c, f->target, black);
  const int direct = x->mode == 3 || x->mode == 6;
  if (!direct && img(x->dev, &x->rgb, width, height, DXGI_FORMAT_R16G16B16A16_UNORM, 1, NULL, 0)) return -1;
  ID3D11RenderTargetView *first = direct ? f->target : x->rgb.r; ID3D11ShaderResourceView *yuv[3] = {x->plane[0].v, x->plane[1].v, x->plane[2].v};
  D3D11_VIEWPORT v = direct ? (D3D11_VIEWPORT){dx, dy, ow, oh, 0, 1} : (D3D11_VIEWPORT){0, 0, width, height, 0, 1};
  ID3D11DeviceContext_OMSetRenderTargets(c, 1, &first, NULL); ID3D11DeviceContext_RSSetViewports(c, 1, &v);
  ID3D11DeviceContext_PSSetShaderResources(c, 0, 3, yuv); ID3D11DeviceContext_PSSetShader(c, x->conv, NULL, 0); ID3D11DeviceContext_Draw(c, 3, 0);
  if (x->mode == 1) { // FSR1: EASU then RCAS
    if (img(x->dev, &x->mid, ow, oh, DXGI_FORMAT_R16G16B16A16_UNORM, 1, NULL, 0)) return -1;
    float w = width, h = height; struct { float e[16]; float r[4]; int32_t off[2]; float lv, pad; } k = {{w/ow, h/oh, .5f*w/ow-.5f, .5f*h/oh-.5f, 1/w, 1/h, 1/w, -1/h, -1/w, 2/h, 1/w, 2/h, 0, 4/h, 0, 0}, {exp2f(-.2f)}, {dx, dy}, 1023, 0};
    ID3D11DeviceContext_UpdateSubresource(c, (ID3D11Resource *)x->b2, 0, NULL, &k, 0, 0);
    pass(c, x->easu, x->mid.r, 0, 0, ow, oh, x->rgb.v, NULL); pass(c, x->rcas, f->target, dx, dy, ow, oh, x->mid.v, NULL);
  } else if (x->mode == 2) { // Lanczos3 in linear light, two passes
    if (img(x->dev, &x->mid, ow, height, DXGI_FORMAT_R16G16B16A16_FLOAT, 1, NULL, 0) || weights(x, &x->wx, width, ow) || weights(x, &x->wy, height, oh)) return -1;
    struct { int32_t off[2], vert, tr; float lv; int32_t taps, pad[18]; } k = {{0, 0}, 0, 1, 1023, taps_for(width, ow), {0}};
    ID3D11DeviceContext_UpdateSubresource(c, (ID3D11Resource *)x->b2, 0, NULL, &k, 0, 0); pass(c, x->down, x->mid.r, 0, 0, ow, height, x->rgb.v, x->wx.v);
    k.off[0] = dx; k.off[1] = dy; k.vert = 1; k.taps = taps_for(height, oh);
    ID3D11DeviceContext_UpdateSubresource(c, (ID3D11Resource *)x->b2, 0, NULL, &k, 0, 0); pass(c, x->down, f->target, dx, dy, ow, oh, x->mid.v, x->wy.v);
  }
  else if (x->mode == 4) { // MAKO, one pass
    struct { float sz[4], sharp, lv; int32_t off[2]; float pad[16]; } k = {{width, height, ow, oh}, .5f, 1023, {dx, dy}, {0}};
    ID3D11DeviceContext_UpdateSubresource(c, (ID3D11Resource *)x->b2, 0, NULL, &k, 0, 0); pass(c, x->mako, f->target, dx, dy, ow, oh, x->rgb.v, NULL);
  } else if (x->mode == 5) { // LS1, four compute stages and a copy
    if (img(x->dev, &x->la, width, height, DXGI_FORMAT_R8G8B8A8_UNORM, 2, NULL, 0) || img(x->dev, &x->lb, width, height, DXGI_FORMAT_R8G8B8A8_UNORM, 2, NULL, 0) ||
        img(x->dev, &x->lf, width * 2, height * 2, DXGI_FORMAT_R8_SNORM, 2, NULL, 0) || img(x->dev, &x->lo, ow, oh, DXGI_FORMAT_R16G16B16A16_FLOAT, 2, NULL, 0)) return -1;
    const uint32_t k[12] = {width, height, width, height, 0, 0, 0, 0, ow, oh, 0, 0}; ID3D11DeviceContext_UpdateSubresource(c, (ID3D11Resource *)x->lsb, 0, NULL, k, 0, 0);
    ID3D11DeviceContext_OMSetRenderTargets(c, 0, NULL, NULL); ID3D11DeviceContext_CSSetConstantBuffers(c, 0, 1, &x->lsb); ID3D11DeviceContext_CSSetSamplers(c, 0, 1, &x->samp);
    struct { ID3D11ShaderResourceView *a, *b; ID3D11UnorderedAccessView *o; int w, h; } st[4] = {{x->rgb.v, NULL, x->la.u, width, height}, {x->la.v, NULL, x->lb.u, width, height}, {x->lb.v, NULL, x->lf.u, width, height}, {x->lf.v, x->rgb.v, x->lo.u, ow, oh}};
    ID3D11ShaderResourceView *none[2] = {0}; ID3D11UnorderedAccessView *nou = NULL;
    for (int i = 0; i < 4; ++i) { ID3D11ShaderResourceView *in[2] = {st[i].a, st[i].b}; ID3D11DeviceContext_CSSetShader(c, x->ls1[i], NULL, 0); ID3D11DeviceContext_CSSetUnorderedAccessViews(c, 0, 1, &st[i].o, NULL);
      ID3D11DeviceContext_CSSetShaderResources(c, 0, 2, in); ID3D11DeviceContext_Dispatch(c, (st[i].w + 15) / 16, (st[i].h + 15) / 16, 1); ID3D11DeviceContext_CSSetShaderResources(c, 0, 2, none); }
    ID3D11DeviceContext_CSSetUnorderedAccessViews(c, 0, 1, &nou, NULL);
    struct { int32_t off[2]; float lv, pad[21]; } q = {{dx, dy}, ten ? 1023 : 255, {0}}; ID3D11DeviceContext_UpdateSubresource(c, (ID3D11Resource *)x->b2, 0, NULL, &q, 0, 0);
    pass(c, x->copy, f->target, dx, dy, ow, oh, x->lo.v, NULL);
  }
  return 1;
}
M7_MEDIA_EXPORT const M7MediaV1 *m7_get_provider_v1(const char *contract) {
  static const M7MediaV1 filter = {.version = M7_MEDIA_ABI, .size = sizeof filter, .id = "core.video-filter.scaler", .contract = "video-filter/1", .open = f_open, .close = f_close, .filter = f_filter};
  static const M7DrawMediaV1 draw = {.base = {.version = M7_MEDIA_ABI, .size = sizeof draw, .id = "core.video-draw.scaler", .contract = "video-draw/1", .open = d_open, .close = d_close}, .effect = effect};
  return !strcmp(contract, "video-filter/1") ? &filter : !strcmp(contract, "video-draw/1") ? &draw.base : NULL;
}
