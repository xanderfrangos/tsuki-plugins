#pragma once
// Text and shapes on a transparent image, with Windows' GDI+. Slow enough
// (a millisecond or so) that a stream's drawing thread should not wait for it.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
namespace Gdiplus { using std::max; using std::min; }
#include <gdiplus.h>

using Colour = uint32_t; // 0xAARRGGBB, not premultiplied
inline Colour fade(Colour c, float by) { return (c & 0xffffff) | Colour((c >> 24) * by + 0.5f) << 24; }

// Keep one for as long as any canvas is in use. Not from DllMain.
class Gdi {
public:
  Gdi() { Gdiplus::GdiplusStartupInput in; ok = Gdiplus::GdiplusStartup(&token, &in, nullptr) == Gdiplus::Ok; }
  ~Gdi() { if (ok) Gdiplus::GdiplusShutdown(token); }
  bool ok = false;
private:
  ULONG_PTR token = 0;
};

class Canvas {
public:
  enum Align { Left, Centre, Right };
  // Everything after this is in units of scale pixels.
  Canvas(int w, int h, float scaling) : width(w), height(h), scale(scaling), data(size_t(w) * h),
      bitmap(w, h, w * 4, PixelFormat32bppPARGB, reinterpret_cast<BYTE *>(data.data())), g(&bitmap) {
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias); // ClearType needs an opaque background
    g.ScaleTransform(scale, scale);
  }
  const uint32_t *pixels() { g.Flush(Gdiplus::FlushIntentionSync); return data.data(); }

  void box(float x, float y, float w, float h, float radius, Colour c) {
    Gdiplus::SolidBrush brush{Gdiplus::Color(c)};
    if (radius <= 0) { g.FillRectangle(&brush, x, y, w, h); return; }
    Gdiplus::GraphicsPath path;
    round(path, x, y, w, h, radius);
    g.FillPath(&brush, &path);
  }
  void outline(float x, float y, float w, float h, float radius, float thick, Colour c) {
    Gdiplus::Pen pen(Gdiplus::Color(c), thick);
    Gdiplus::GraphicsPath path;
    round(path, x, y, w, h, radius);
    g.DrawPath(&pen, &path);
  }
  void line(float x0, float y0, float x1, float y1, float thick, Colour c) {
    Gdiplus::Pen pen(Gdiplus::Color(c), thick);
    g.DrawLine(&pen, x0, y0, x1, y1);
  }
  void lines(const std::vector<Gdiplus::PointF> &p, float thick, Colour c) {
    if (p.size() < 2) return;
    Gdiplus::Pen pen(Gdiplus::Color(c), thick);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    g.DrawLines(&pen, p.data(), INT(p.size()));
  }
  void area(const std::vector<Gdiplus::PointF> &p, Colour c) {
    if (p.size() < 3) return;
    Gdiplus::SolidBrush brush{Gdiplus::Color(c)};
    g.FillPolygon(&brush, p.data(), INT(p.size()));
  }
  // y is the top of the line. Returns the width it took.
  float text(float x, float y, const std::wstring &s, float size, bool bold, Colour c, Align align = Left) {
    Gdiplus::Font &f = font(size, bold);
    Gdiplus::SolidBrush brush{Gdiplus::Color(c)};
    const float w = measure(s, f);
    g.DrawString(s.c_str(), INT(s.size()), &f, Gdiplus::PointF(align == Right ? x - w : align == Centre ? x - w / 2 : x, y), format(), &brush);
    return w;
  }
  float textWidth(const std::wstring &s, float size, bool bold) { return measure(s, font(size, bold)); }

  const int width, height;
  const float scale;

private:
  std::vector<uint32_t> data;
  Gdiplus::Bitmap bitmap;
  Gdiplus::Graphics g;
  struct Cached { float size; bool bold; std::unique_ptr<Gdiplus::Font> font; };
  std::vector<Cached> fonts;

  static const Gdiplus::StringFormat *format() { return Gdiplus::StringFormat::GenericTypographic(); }
  Gdiplus::Font &font(float size, bool bold) {
    for (auto &f : fonts) if (f.size == size && f.bold == bold) return *f.font;
    // GDI+ only knows regular and bold, so the semibold is a family of its own.
    std::unique_ptr<Gdiplus::Font> f(new Gdiplus::Font(bold ? L"Segoe UI Semibold" : L"Segoe UI", size, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel));
    fonts.push_back({size, bold, std::move(f)});
    return *fonts.back().font;
  }
  float measure(const std::wstring &s, Gdiplus::Font &f) {
    Gdiplus::RectF box;
    g.MeasureString(s.c_str(), INT(s.size()), &f, Gdiplus::PointF(0, 0), format(), &box);
    return box.Width;
  }
  static void round(Gdiplus::GraphicsPath &path, float x, float y, float w, float h, float r) {
    const float d = std::min({r * 2, w, h});
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
  }
};
