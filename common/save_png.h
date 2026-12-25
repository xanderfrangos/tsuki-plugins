#pragma once
// Only for tests: saves premultiplied BGRA pixels as a PNG file.
#ifdef _WIN32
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
#else
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include <algorithm>
inline bool savePng(const char *path, const uint32_t *pixels, int w, int h) { // not compressed
  const auto number = [](std::string &s, uint32_t v) { for (int by = 24; by >= 0; by -= 8) s += char(v >> by); };
  std::string rows, data("\x78\x01", 2), all("\x89PNG\r\n\x1a\n", 8), head;
  for (int y = 0; y < h; ++y) {
    rows += '\0';
    for (int x = 0; x < w; ++x) {
      const uint32_t p = pixels[size_t(y) * w + x], a = p >> 24;
      for (const int by : {16, 8, 0}) rows += char(a ? ((p >> by & 255) * 255 + a / 2) / a : 0);
      rows += char(a);
    }
  }
  uint32_t one = 1, two = 0;
  for (const char c : rows) { one = (one + uint8_t(c)) % 65521; two = (two + one) % 65521; }
  for (size_t at = 0; at < rows.size(); at += 65535) {
    const auto n = uint32_t(std::min<size_t>(65535, rows.size() - at));
    for (const uint32_t v : {uint32_t(at + n == rows.size()), n & 255, n >> 8, ~n & 255, ~n >> 8 & 255}) data += char(v);
    data.append(rows, at, n);
  }
  number(data, two << 16 | one);
  number(head, uint32_t(w)); number(head, uint32_t(h)); head += std::string("\x08\x06\0\0\0", 5);
  const auto part = [&](const char *kind, const std::string &s) {
    const std::string body = kind + s;
    uint32_t sum = ~0u;
    for (const char c : body) { sum ^= uint8_t(c); for (int i = 0; i < 8; ++i) sum = sum >> 1 ^ (sum & 1 ? 0xedb88320u : 0); }
    number(all, uint32_t(s.size())); all += body; number(all, ~sum);
  };
  part("IHDR", head); part("IDAT", data); part("IEND", "");
  std::FILE *f = std::fopen(path, "wb");
  const bool ok = f && std::fwrite(all.data(), 1, all.size(), f) == all.size();
  return f && !std::fclose(f) && ok;
}
#endif
