#pragma once
// Only for tests: saves premultiplied BGRA pixels as a PNG file.
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <string>
namespace Gdiplus { using std::max; using std::min; }
#include <gdiplus.h>
inline bool savePng(const char *path, const uint32_t *pixels, int w, int h) {
  static ULONG_PTR token = 0;
  if (!token) { Gdiplus::GdiplusStartupInput in; Gdiplus::GdiplusStartup(&token, &in, nullptr); }
  const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
  Gdiplus::Bitmap in(w, h, w * 4, PixelFormat32bppPARGB, reinterpret_cast<BYTE *>(const_cast<uint32_t *>(pixels)));
  const std::string s = path;
  return in.Save(std::wstring(s.begin(), s.end()).c_str(), &png, nullptr) == Gdiplus::Ok;
}
