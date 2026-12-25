#pragma once
// Text and shapes on a transparent image, with Windows' Direct2D and DirectWrite.
// It draws on the processor, so it never touches the graphics device Tsuki lends.
// That takes a millisecond or more. A stream's drawing thread should not wait for it.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1.h>
#include <dwrite_3.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

using Colour = uint32_t; // 0xAARRGGBB, not premultiplied
inline Colour fade(Colour c, float by) { return (c & 0xffffff) | Colour(std::min(255.0f, (c >> 24) * by + 0.5f)) << 24; }

struct Box {
  float x, y, w, h;
  float right() const { return x + w; }
  float bottom() const { return y + h; }
  float middle() const { return y + h / 2; }
  float centre() const { return x + w / 2; }
  Box grown(float by) const { return {x - by, y - by, w + by * 2, h + by * 2}; }
  Box moved(float dx, float dy) const { return {x + dx, y + dy, w, h}; }
};
struct Spot { float x, y; };
enum class Align { Left, Centre, Right };
struct Type { // display is for titles, in the Gamepad UI's second typeface
  float size;
  int weight = 400;
  float spacing = 0;
  bool display = false;
};

// Windows' drawing libraries and the typefaces. Keep one for as long as any
// canvas is in use, on one thread at a time. Not from DllMain.
class Ink {
public:
  template <class T> using Com = Microsoft::WRL::ComPtr<T>;
  explicit Ink(bool tv) : tv(tv) {
    ok = SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf())) &&
         SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown **>(write.GetAddressOf())));
    if (ok && tv && !loadFonts()) fonts.Reset(); // Windows' typeface then
    // As light as the fork's text, which Qt draws
    Com<IDWriteFactory2> two;
    Com<IDWriteRenderingParams2> light;
    if (ok && SUCCEEDED(write.As(&two)) && SUCCEEDED(two->CreateCustomRenderingParams(1, 0, 0, 0, DWRITE_PIXEL_GEOMETRY_FLAT,
        DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC, DWRITE_GRID_FIT_MODE_DEFAULT, &light))) look = light;
  }
  ~Ink() {
    kept.clear(); fonts.Reset();
    if (loader) write->UnregisterFontFileLoader(loader.Get());
  }
  Ink(const Ink &) = delete;
  Ink &operator=(const Ink &) = delete;

  struct Face { Type type; Com<IDWriteTextFormat> format; float ascent, height; };
  const Face &face(Type t) {
    if (!fonts && t.weight == 500) t.weight = 400; // Segoe UI has no medium
    for (auto &f : kept)
      if (f.type.size == t.size && f.type.weight == t.weight && f.type.display == t.display) return f;
    Face f{t, nullptr, t.size, t.size * 1.2f};
    const wchar_t *family = !fonts ? L"Segoe UI" : t.display ? L"Sora" : L"Figtree";
    write->CreateTextFormat(family, fonts.Get(), DWRITE_FONT_WEIGHT(t.weight), DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, t.size, L"en-us", &f.format);
    Com<IDWriteFontCollection> all = fonts;
    if (!all) write->GetSystemFontCollection(&all);
    UINT32 index = 0; BOOL exists = FALSE;
    Com<IDWriteFontFamily> found; Com<IDWriteFont> font;
    if (f.format && all && SUCCEEDED(all->FindFamilyName(family, &index, &exists)) && exists && SUCCEEDED(all->GetFontFamily(index, &found)) &&
        SUCCEEDED(found->GetFirstMatchingFont(DWRITE_FONT_WEIGHT(t.weight), DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &font))) {
      DWRITE_FONT_METRICS m{};
      font->GetMetrics(&m);
      f.ascent = t.size * m.ascent / m.designUnitsPerEm;
      f.height = t.size * (m.ascent + m.descent) / m.designUnitsPerEm;
      f.format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, f.height, f.ascent);
    }
    kept.push_back(std::move(f));
    return kept.back();
  }
  Com<IDWriteTextLayout> layout(const std::wstring &s, const Type &t, float width = 1e6f, bool wrap = false) {
    const Face &f = face(t);
    Com<IDWriteTextLayout> l;
    if (!f.format || FAILED(write->CreateTextLayout(s.c_str(), UINT32(s.size()), f.format.Get(), width, 1e6f, &l))) return nullptr;
    l->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    Com<IDWriteTextLayout1> one;
    if (t.spacing && SUCCEEDED(l.As(&one))) one->SetCharacterSpacing(0, t.spacing, 0, {0, UINT32(s.size())});
    return l;
  }
  float width(const std::wstring &s, const Type &t) {
    DWRITE_TEXT_METRICS m{};
    if (auto l = layout(s, t)) l->GetMetrics(&m);
    return m.widthIncludingTrailingWhitespace;
  }
  float height(const Type &t) { return face(t).height; }
  float wrapped(const std::wstring &s, const Type &t, float width) { // the height it takes
    DWRITE_TEXT_METRICS m{};
    if (auto l = layout(s, t, width, true)) l->GetMetrics(&m);
    return m.height;
  }

  bool ok = false;
  const bool tv;
  Com<ID2D1Factory> factory;
  Com<IDWriteFactory> write;
  Com<IDWriteRenderingParams> look;

private:
  Com<IDWriteInMemoryFontFileLoader> loader;
  Com<IDWriteFontCollection> fonts;
  std::vector<Face> kept;

  // From fonts.rc, in whichever program or DLL this is compiled into
  bool loadFonts() {
    static const int here = 0;
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&here), &self);
    Com<IDWriteFactory5> five;
    Com<IDWriteFontSetBuilder1> builder;
    if (FAILED(write.As(&five)) || FAILED(five->CreateInMemoryFontFileLoader(&loader)) || FAILED(five->RegisterFontFileLoader(loader.Get()))) { loader.Reset(); return false; }
    if (FAILED(five->CreateFontSetBuilder(&builder))) return false;
    for (int id = 201; id <= 205; ++id) {
      const HRSRC at = FindResourceW(self, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10)); // RCDATA
      const HGLOBAL data = at ? LoadResource(self, at) : nullptr;
      Com<IDWriteFontFile> file;
      if (!data || FAILED(loader->CreateInMemoryFontFileReference(five.Get(), LockResource(data), SizeofResource(self, at), nullptr, &file)) ||
          FAILED(builder->AddFontFile(file.Get()))) return false;
    }
    Com<IDWriteFontSet> set;
    Com<IDWriteFontCollection1> collection;
    if (FAILED(builder->CreateFontSet(&set)) || FAILED(five->CreateFontCollectionFromFontSet(set.Get(), &collection))) return false;
    fonts = collection;
    return true;
  }
};

class Canvas {
public:
  explicit Canvas(Ink &ink) : ink(ink) {}
  ~Canvas() { drop(); }
  Canvas(const Canvas &) = delete;
  Canvas &operator=(const Canvas &) = delete;

  // Starts an image of w by h pixels, empty or as a copy of one of the same
  // size. Positions after this are in units of scale pixels.
  bool begin(int w, int h, float scaling, const Canvas *from = nullptr) {
    if (w < 1 || h < 1 || !ink.ok) return false;
    if (w != width || h != height) {
      drop();
      BITMAPINFO info{};
      info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
      dc = CreateCompatibleDC(nullptr);
      bitmap = dc ? CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
      if (!bitmap) { drop(); return false; }
      before = SelectObject(dc, bitmap);
      width = w; height = h;
    }
    if (!g) {
      const D2D1_RENDER_TARGET_PROPERTIES p = {D2D1_RENDER_TARGET_TYPE_SOFTWARE, {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED},
        96, 96, D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT};
      if (FAILED(ink.factory->CreateDCRenderTarget(&p, &g)) || FAILED(g->CreateSolidColorBrush(D2D1::ColorF(0), &brush))) { drop(); return false; }
    }
    GdiFlush();
    if (from && from->width == w && from->height == h) std::memcpy(bits, from->bits, size_t(w) * h * 4);
    else std::memset(bits, 0, size_t(w) * h * 4);
    const RECT all{0, 0, w, h};
    if (FAILED(g->BindDC(dc, &all))) { drop(); return false; }
    scale = scaling;
    g->BeginDraw();
    g->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale));
    g->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    g->SetTextRenderingParams(ink.look.Get());
    g->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); // ClearType needs an opaque background
    return true;
  }
  bool end() {
    const HRESULT hr = g->EndDraw();
    GdiFlush();
    if (FAILED(hr)) { g.Reset(); brush.Reset(); }
    return SUCCEEDED(hr);
  }
  // After end(): puts an even layer of black under everything
  void darken(uint8_t alpha) {
    auto *p = static_cast<uint32_t *>(bits);
    for (size_t i = 0, n = size_t(width) * height; i < n; ++i) p[i] += ((255 - (p[i] >> 24)) * alpha + 127) / 255 << 24;
  }
  // Premultiplied, after end()
  const uint32_t *pixels() const { return static_cast<const uint32_t *>(bits); }

  void box(const Box &b, float radius, Colour c) {
    if (radius > 0) g->FillRoundedRectangle(rounded(b, radius), ink_(c));
    else g->FillRectangle(rect(b), ink_(c));
  }
  void outline(const Box &b, float radius, float thick, Colour c) { // centred on the edge
    if (radius > 0) g->DrawRoundedRectangle(rounded(b, radius), ink_(c), thick);
    else g->DrawRectangle(rect(b), ink_(c), thick);
  }
  void line(Spot a, Spot b, float thick, Colour c, bool dashed = false) {
    if (dashed && !dash) {
      const D2D1_STROKE_STYLE_PROPERTIES p = {D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_MITER, 10, D2D1_DASH_STYLE_CUSTOM, 0};
      const float dashes[] = {4, 2};
      ink.factory->CreateStrokeStyle(&p, dashes, 2, &dash);
    }
    g->DrawLine({a.x, a.y}, {b.x, b.y}, ink_(c), thick, dashed ? dash.Get() : nullptr);
  }
  void lines(const std::vector<Spot> &p, float thick, Colour c, bool round = false) {
    if (p.size() < 2) return;
    if (round && !roundly) {
      const D2D1_STROKE_STYLE_PROPERTIES s = {D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND, 10, D2D1_DASH_STYLE_SOLID, 0};
      ink.factory->CreateStrokeStyle(&s, nullptr, 0, &roundly);
    }
    if (auto shape = path(p, false)) g->DrawGeometry(shape.Get(), ink_(c), thick, round ? roundly.Get() : bevel());
  }
  void area(const std::vector<Spot> &p, Colour c) {
    if (p.size() < 3) return;
    if (auto shape = path(p, true)) g->FillGeometry(shape.Get(), ink_(c));
  }
  void clip(const Box &b) { g->PushAxisAlignedClip(rect(b), D2D1_ANTIALIAS_MODE_ALIASED); }
  void unclip() { g->PopAxisAlignedClip(); }
  // One line, in the middle of the box from top to bottom. Text that is too long
  // ends in dots if elide is set.
  void text(const Box &b, const std::wstring &s, const Type &t, Colour c, Align align = Align::Left, bool elide = false) {
    if (s.empty()) return;
    auto l = ink.layout(s, t, elide ? std::max(1.0f, b.w) : 1e6f);
    if (!l) return;
    if (elide) {
      const DWRITE_TRIMMING cut = {DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
      Ink::Com<IDWriteInlineObject> dots;
      if (SUCCEEDED(ink.write->CreateEllipsisTrimmingSign(ink.face(t).format.Get(), &dots))) l->SetTrimming(&cut, dots.Get());
    }
    DWRITE_TEXT_METRICS m{};
    l->GetMetrics(&m);
    // Spacing after the last letter doesn't count
    const float w = m.widthIncludingTrailingWhitespace - t.spacing;
    const float x = align == Align::Right ? b.right() - w : align == Align::Centre ? b.centre() - w / 2 : b.x;
    g->DrawTextLayout({x, b.middle() - ink.height(t) / 2}, l.Get(), ink_(c), D2D1_DRAW_TEXT_OPTIONS_NONE);
  }
  // Several lines, centred
  void paragraph(const Box &b, const std::wstring &s, const Type &t, Colour c) {
    auto l = ink.layout(s, t, b.w, true);
    if (!l) return;
    l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    g->DrawTextLayout({b.x, b.y}, l.Get(), ink_(c), D2D1_DRAW_TEXT_OPTIONS_NONE);
  }
  // The fork's soft shadow (drawCardShadow in overlaypainter.cpp): a solid body
  // whose edges fade out, in pieces that meet on whole pixels.
  void shadow(const Box &card, float radius, float blur, float down, float opacity) {
    const float left = std::round(card.x * scale), top = std::round((card.y + down) * scale), right = std::round(card.right() * scale),
                bottom = std::round((card.bottom() + down) * scale), r = std::min(std::round(radius * scale), std::floor(std::min(right - left, bottom - top) / 2)),
                b = std::max(1.0f, std::round(blur * scale));
    const float w = right - left - 2 * r, h = bottom - top - 2 * r;
    g->SetTransform(D2D1::Matrix3x2F::Identity());
    g->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
    const auto corners = falloff(r / (r + b), opacity), edges = falloff(0, opacity);
    auto corner = [&](float cx, float cy, float x, float y) {
      Ink::Com<ID2D1RadialGradientBrush> fill;
      const D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES p = {{cx, cy}, {0, 0}, r + b, r + b};
      if (corners && SUCCEEDED(g->CreateRadialGradientBrush(&p, nullptr, corners.Get(), &fill))) g->FillRectangle(D2D1::RectF(x, y, x + r + b, y + r + b), fill.Get());
    };
    auto edge = [&](Spot from, Spot to, const Box &a) {
      Ink::Com<ID2D1LinearGradientBrush> fill;
      const D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES p = {{from.x, from.y}, {to.x, to.y}};
      if (edges && SUCCEEDED(g->CreateLinearGradientBrush(&p, nullptr, edges.Get(), &fill))) g->FillRectangle(rect(a), fill.Get());
    };
    corner(left + r, top + r, left - b, top - b); corner(right - r, top + r, right - r, top - b);
    corner(left + r, bottom - r, left - b, bottom - r); corner(right - r, bottom - r, right - r, bottom - r);
    edge({0, top}, {0, top - b}, {left + r, top - b, w, b}); edge({0, bottom}, {0, bottom + b}, {left + r, bottom, w, b});
    edge({left, 0}, {left - b, 0}, {left - b, top + r, b, h}); edge({right, 0}, {right + b, 0}, {right, top + r, b, h});
    const Colour body = fade(0xff000000, opacity);
    box({left + r, top, w, bottom - top}, 0, body); box({left, top + r, r, h}, 0, body); box({right - r, top + r, r, h}, 0, body);
    g->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    g->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale));
  }

  Ink &ink;
  int width = 0, height = 0;
  float scale = 1;

private:
  HDC dc = nullptr;
  HBITMAP bitmap = nullptr;
  HGDIOBJ before = nullptr;
  void *bits = nullptr;
  Ink::Com<ID2D1DCRenderTarget> g;
  Ink::Com<ID2D1SolidColorBrush> brush;
  Ink::Com<ID2D1StrokeStyle> dash, roundly, bevelled;

  void drop() {
    g.Reset(); brush.Reset();
    if (dc && before) SelectObject(dc, before);
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
    dc = nullptr; bitmap = nullptr; before = nullptr; bits = nullptr; width = height = 0;
  }
  ID2D1Brush *ink_(Colour c) { brush->SetColor(colour(c)); return brush.Get(); }
  // Spikes in a graph would grow long points with sharp corners.
  ID2D1StrokeStyle *bevel() {
    const D2D1_STROKE_STYLE_PROPERTIES s = {D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_BEVEL, 10, D2D1_DASH_STYLE_SOLID, 0};
    if (!bevelled) ink.factory->CreateStrokeStyle(&s, nullptr, 0, &bevelled);
    return bevelled.Get();
  }
  static D2D1_COLOR_F colour(Colour c) { return D2D1::ColorF((c >> 16 & 255) / 255.0f, (c >> 8 & 255) / 255.0f, (c & 255) / 255.0f, (c >> 24) / 255.0f); }
  static D2D1_RECT_F rect(const Box &b) { return {b.x, b.y, b.right(), b.bottom()}; }
  static D2D1_ROUNDED_RECT rounded(const Box &b, float radius) { const float r = std::min({radius, b.w / 2, b.h / 2}); return {rect(b), r, r}; }
  Ink::Com<ID2D1PathGeometry> path(const std::vector<Spot> &p, bool filled) {
    Ink::Com<ID2D1PathGeometry> shape; Ink::Com<ID2D1GeometrySink> sink;
    if (FAILED(ink.factory->CreatePathGeometry(&shape)) || FAILED(shape->Open(&sink))) return nullptr;
    sink->BeginFigure({p[0].x, p[0].y}, filled ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
    static_assert(sizeof(Spot) == sizeof(D2D1_POINT_2F), "same layout");
    sink->AddLines(reinterpret_cast<const D2D1_POINT_2F *>(p.data() + 1), UINT32(p.size() - 1));
    sink->EndFigure(filled ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
    return SUCCEEDED(sink->Close()) ? shape : nullptr;
  }
  // exp(-4.5t^2), as in the fork, scaled so that it ends in nothing
  Ink::Com<ID2D1GradientStopCollection> falloff(float start, float opacity) {
    D2D1_GRADIENT_STOP stops[9];
    const float tail = std::exp(-4.5f);
    for (int i = 0; i <= 8; ++i) {
      const float t = i / 8.0f, strength = (std::exp(-4.5f * t * t) - tail) / (1 - tail);
      stops[i] = {start + (1 - start) * t, {0, 0, 0, opacity * strength}};
    }
    Ink::Com<ID2D1GradientStopCollection> all;
    g->CreateGradientStopCollection(stops, 9, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &all);
    return all;
  }
};
