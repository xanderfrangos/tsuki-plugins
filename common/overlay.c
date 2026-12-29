#include "overlay.h"
#include "draw_d3d11.h" // from Tsuki's SDK examples

struct Overlay {
  Quad quad;
  ID3D11Device *device; // lent, outlives us
  ID3D11Texture2D *texture;
  ID3D11ShaderResourceView *view;
  int width, height;
};

static void drop(Overlay *o) {
  if (o->view) ID3D11ShaderResourceView_Release(o->view);
  if (o->texture) ID3D11Texture2D_Release(o->texture);
  o->view = NULL; o->texture = NULL; o->width = o->height = 0;
}
Overlay *overlay_open(const StreamingOpenV1 *info) {
  ID3D11Device *device = lent_device(info);
  Overlay *o = device ? calloc(1, sizeof(*o)) : NULL;
  if (!o) return NULL;
  o->device = device;
  if (quad_open(&o->quad, device, NULL)) return o;
  free(o);
  return NULL;
}
void overlay_close(Overlay *o) {
  if (!o) return;
  drop(o);
  quad_close(&o->quad);
  free(o);
}
int overlay_upload(Overlay *o, const StreamingDrawFrameV1 *frame, const uint32_t *pixels, int width, int height) {
  if (width != o->width || height != o->height) {
    drop(o);
    const D3D11_TEXTURE2D_DESC d = {.Width = (UINT)width, .Height = (UINT)height, .MipLevels = 1, .ArraySize = 1,
      .Format = DXGI_FORMAT_B8G8R8A8_UNORM, .SampleDesc = {1, 0}, .BindFlags = D3D11_BIND_SHADER_RESOURCE};
    if (FAILED(ID3D11Device_CreateTexture2D(o->device, &d, NULL, &o->texture)) ||
        FAILED(ID3D11Device_CreateShaderResourceView(o->device, (ID3D11Resource *)o->texture, NULL, &o->view))) { drop(o); return 0; }
    o->width = width; o->height = height;
  }
  ID3D11DeviceContext_UpdateSubresource((ID3D11DeviceContext *)frame->context, (ID3D11Resource *)o->texture, 0, NULL, pixels, (UINT)width * 4, 0);
  return 1;
}
void overlay_draw(Overlay *o, const StreamingDrawFrameV1 *frame, int x, int y) { overlay_draw_over(o, frame, x, y, 0); }
void overlay_draw_over(Overlay *o, const StreamingDrawFrameV1 *frame, int x, int y, float black) {
  ID3D11DeviceContext *ctx = (ID3D11DeviceContext *)frame->context;
  const float none[4] = {0, 0, 0, black}, all[4] = {0, 0, 1, 1};
  const float at[4] = {(float)x / frame->width, (float)y / frame->height, (float)o->width / frame->width, (float)o->height / frame->height};
  ID3D11DeviceContext_ClearRenderTargetView(ctx, (ID3D11RenderTargetView *)frame->target, none);
  if (o->view) quad_draw(&o->quad, ctx, o->view, all, at, 0);
}
