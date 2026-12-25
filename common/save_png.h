#pragma once
#include "canvas.h"
// Saves premultiplied BGRA over a mid-tone background, for looking at in tests.
inline bool savePng(const std::string &path, const uint32_t *pixels, int w, int h, uint32_t back = 0xff5a6b52) {
  Gdiplus::Bitmap out(w, h, PixelFormat32bppARGB);
  { Gdiplus::Graphics g(&out);
    g.Clear(Gdiplus::Color(back));
    Gdiplus::Bitmap in(w, h, w * 4, PixelFormat32bppPARGB, reinterpret_cast<BYTE *>(const_cast<uint32_t *>(pixels)));
    g.DrawImage(&in, 0, 0, w, h); }
  const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
  return out.Save(std::wstring(path.begin(), path.end()).c_str(), &png, nullptr) == Gdiplus::Ok;
}
