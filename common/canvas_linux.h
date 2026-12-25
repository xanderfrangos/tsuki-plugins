#pragma once
// canvas.h for Linux, with FreeType. It draws the text, and its rasterizer fills
// all other shapes too. Both looks use the Gamepad UI's typefaces, from fonts.S.
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include FT_STROKER_H
#include <cwchar>
#include <map>
#include <type_traits>
#include "shapes.h"

extern "C" {
#define FONT(name) extern const unsigned char tsuki_font_##name[], tsuki_font_##name##_end[];
FONT(regular) FONT(medium) FONT(semibold) FONT(bold) FONT(display)
#undef FONT
}

// The typefaces. Keep one for as long as any canvas is in use, on one thread at a time.
class Ink {
public:
  explicit Ink(bool tv) : tv(tv) {
    if (FT_Init_FreeType(&library)) { library = nullptr; return; }
    const struct { const unsigned char *from, *to; } files[] = {{tsuki_font_regular, tsuki_font_regular_end}, {tsuki_font_medium, tsuki_font_medium_end},
      {tsuki_font_semibold, tsuki_font_semibold_end}, {tsuki_font_bold, tsuki_font_bold_end}, {tsuki_font_display, tsuki_font_display_end}};
    ok = !FT_Stroker_New(library, &stroker);
    for (int i = 0; ok && i < 5; ++i) ok = !FT_New_Memory_Face(library, files[i].from, FT_Long(files[i].to - files[i].from), 0, &faces[i]);
  }
  ~Ink() {
    for (auto &known : glyphs) for (auto &g : known) FT_Outline_Done(library, &g.second.shape);
    if (stroker) FT_Stroker_Done(stroker);
    if (library) FT_Done_FreeType(library); // takes the typefaces with it
  }
  Ink(const Ink &) = delete;
  Ink &operator=(const Ink &) = delete;

  struct Glyph { FT_Outline shape{}; float advance = 0, unit = 1; }; // the shape in 1/unit of the type's size
  const Glyph &glyph(const Type &t, wchar_t c) {
    const int which = index(t);
    const auto known = glyphs[which].find(c);
    if (known != glyphs[which].end()) return known->second;
    FT_Face from = faces[which];
    FT_UInt at = FT_Get_Char_Index(from, FT_ULong(c));
    if (!at) for (FT_Face other : others()) if (const FT_UInt found = FT_Get_Char_Index(other, FT_ULong(c))) { from = other; at = found; break; }
    // PlayStation's cross and circle, if this system has no typeface with them
    if (!at && (c == 0x2715 || c == 0x25cb)) at = FT_Get_Char_Index(from, c == 0x2715 ? 0xd7 : 'O');
    Glyph g;
    if (!FT_Load_Glyph(from, at, FT_LOAD_NO_SCALE) && from->glyph->format == FT_GLYPH_FORMAT_OUTLINE) {
      g.unit = float(from->units_per_EM);
      g.advance = float(from->glyph->metrics.horiAdvance) / g.unit;
      const FT_Outline &o = from->glyph->outline;
      if (o.n_points && (FT_Outline_New(library, FT_UInt(o.n_points), o.n_contours, &g.shape) || FT_Outline_Copy(&o, &g.shape))) g.shape = {};
    }
    return glyphs[which][c] = g;
  }
  float width(const std::wstring &s, const Type &t) {
    float w = 0;
    for (const wchar_t c : s) w += glyph(t, c).advance * t.size + t.spacing;
    return w;
  }
  float ascent(const Type &t) const { const FT_Face f = faces[index(t)]; return t.size * float(f->ascender) / f->units_per_EM; }
  float height(const Type &t) const { const FT_Face f = faces[index(t)]; return t.size * float(f->ascender - f->descender) / f->units_per_EM; }
  // Text in lines no wider than this
  std::vector<std::wstring> lines(const std::wstring &s, const Type &t, float most) {
    std::vector<std::wstring> all(1);
    for (size_t at = 0; at < s.size();) {
      const size_t end = std::min(s.find(L' ', at), s.size());
      const std::wstring word = s.substr(at, end - at), longer = all.back().empty() ? word : all.back() + L" " + word;
      if (all.back().empty() || width(longer, t) <= most) all.back() = longer; else all.push_back(word);
      at = end + 1;
    }
    return all;
  }
  float wrapped(const std::wstring &s, const Type &t, float most) { return height(t) * float(lines(s, t, most).size()); }

  bool ok = false;
  const bool tv;
  FT_Library library = nullptr;
  FT_Stroker stroker = nullptr;

private:
  FT_Face faces[5] = {};
  std::map<wchar_t, Glyph> glyphs[5];
  std::vector<FT_Face> fallback;
  bool looked = false;
  static int index(const Type &t) { return t.display ? 4 : t.weight >= 700 ? 3 : t.weight >= 600 ? 2 : t.weight >= 500 ? 1 : 0; }
  // For names in other scripts: what SteamOS and Debian have
  const std::vector<FT_Face> &others() {
    if (!looked) for (const char *file : {"/usr/share/fonts/noto/NotoSans-Regular.ttf", "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc", "/usr/share/fonts/noto/NotoSansSymbols2-Regular.ttf",
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"}) {
      FT_Face f = nullptr;
      if (!FT_New_Face(library, file, 0, &f)) fallback.push_back(f);
    }
    looked = true;
    return fallback;
  }
};

class Canvas {
public:
  explicit Canvas(Ink &ink) : ink(ink) {}
  Canvas(const Canvas &) = delete;
  Canvas &operator=(const Canvas &) = delete;

  // Starts an image of w by h pixels, empty or as a copy of one of the same
  // size. Positions after this are in units of scale pixels.
  bool begin(int w, int h, float scaling, const Canvas *from = nullptr) {
    if (w < 1 || h < 1 || !ink.ok) return false;
    if (from && from->width == w && from->height == h) bits = from->bits; else bits.assign(size_t(w) * h, 0);
    width = w; height = h; scale = scaling;
    unclip();
    return true;
  }
  bool end() { return true; }
  // After end(): puts an even layer of black under everything
  void darken(uint8_t alpha) { for (uint32_t &p : bits) p += ((255 - (p >> 24)) * alpha + 127) / 255 << 24; }
  const uint32_t *pixels() const { return bits.data(); } // premultiplied

  void box(const Box &b, float radius, Colour c) { Shape s; round(s, b, radius, false); fill(s, c); }
  void outline(const Box &b, float radius, float thick, Colour c) { // centred on the edge
    radius = std::min({radius, b.w / 2, b.h / 2});
    const Box in = b.grown(-thick / 2);
    Shape s;
    round(s, b.grown(thick / 2), radius > 0 ? radius + thick / 2 : 0, false);
    if (in.w > 0 && in.h > 0) round(s, in, radius - thick / 2, true);
    fill(s, c);
  }
  void line(Spot a, Spot b, float thick, Colour c, bool dashed = false) {
    const float length = std::hypot(b.x - a.x, b.y - a.y), dx = (b.x - a.x) / length, dy = (b.y - a.y) / length, nx = -dy * thick / 2, ny = dx * thick / 2;
    if (!(length > 0)) return;
    Shape s;
    for (float from = 0; from < length; from += dashed ? 6 * thick : length) {
      const float to = dashed ? std::min(length, from + 4 * thick) : length;
      const Spot p{a.x + dx * from, a.y + dy * from}, q{a.x + dx * to, a.y + dy * to};
      for (const Spot &at : {Spot{p.x + nx, p.y + ny}, Spot{q.x + nx, q.y + ny}, Spot{q.x - nx, q.y - ny}, Spot{p.x - nx, p.y - ny}}) s.add(place(at));
      s.close();
    }
    fill(s, c);
  }
  // Spikes in a graph would grow long points with sharp corners, so they are cut off.
  void lines(const std::vector<Spot> &p, float thick, Colour c, bool rounded = false) {
    if (p.size() < 2) return;
    FT_Stroker_Set(ink.stroker, FT_Fixed(std::lround(thick * scale * 32)), rounded ? FT_STROKER_LINECAP_ROUND : FT_STROKER_LINECAP_BUTT,
                   rounded ? FT_STROKER_LINEJOIN_ROUND : FT_STROKER_LINEJOIN_BEVEL, 0);
    FT_Vector at = place(p[0]);
    bool good = !FT_Stroker_BeginSubPath(ink.stroker, &at, 1);
    for (size_t i = 1; good && i < p.size(); ++i) { at = place(p[i]); good = !FT_Stroker_LineTo(ink.stroker, &at); }
    FT_UInt points = 0, contours = 0;
    good = good && !FT_Stroker_EndSubPath(ink.stroker) && !FT_Stroker_GetCounts(ink.stroker, &points, &contours);
    FT_Outline o;
    if (!good || !points || FT_Outline_New(ink.library, points, decltype(o.n_contours)(contours), &o)) return;
    o.n_points = 0; o.n_contours = 0;
    FT_Stroker_Export(ink.stroker, &o);
    fill(o, c);
    FT_Outline_Done(ink.library, &o);
  }
  void area(const std::vector<Spot> &p, Colour c) {
    if (p.size() < 3) return;
    Shape s;
    for (const Spot &at : p) s.add(place(at));
    s.close();
    fill(s, c);
  }
  void clip(const Box &b) {
    const auto edge = [&](float v, int most) { return std::clamp(int(std::ceil(v * scale - 0.5f)), 0, most); };
    clipped = {edge(b.x, width), edge(b.y, height), edge(b.right(), width), edge(b.bottom(), height)};
  }
  void unclip() { clipped = {0, 0, width, height}; }
  // One line, in the middle of the box from top to bottom. Text that is too long
  // ends in dots if elide is set.
  void text(const Box &b, std::wstring s, const Type &t, Colour c, Align align = Align::Left, bool elide = false) {
    if (s.empty()) return;
    float w = ink.width(s, t) - t.spacing; // spacing after the last letter doesn't count
    if (elide && w > std::max(1.0f, b.w)) {
      while (!s.empty() && ink.width(s + L"\u2026", t) - t.spacing > b.w) s.pop_back();
      while (!s.empty() && s.back() == L' ') s.pop_back();
      s += L"\u2026";
      w = ink.width(s, t) - t.spacing;
    }
    write({align == Align::Right ? b.right() - w : align == Align::Centre ? b.centre() - w / 2 : b.x, b.middle() - ink.height(t) / 2}, s, t, c);
  }
  // Several lines, centred
  void paragraph(const Box &b, const std::wstring &s, const Type &t, Colour c) {
    float y = b.y;
    for (const std::wstring &one : ink.lines(s, t, b.w)) { write({b.centre() - ink.width(one, t) / 2, y}, one, t, c); y += ink.height(t); }
  }
  // The fork's soft shadow (drawCardShadow in overlaypainter.cpp): a solid body
  // whose edges fade out as exp(-4.5t^2), scaled so that it ends in nothing.
  void shadow(const Box &card, float radius, float blur, float down, float opacity) {
    const float left = std::round(card.x * scale), top = std::round((card.y + down) * scale), right = std::round(card.right() * scale),
                bottom = std::round((card.bottom() + down) * scale), r = std::min(std::round(radius * scale), std::floor(std::min(right - left, bottom - top) / 2)),
                b = std::max(1.0f, std::round(blur * scale)), tail = std::exp(-4.5f);
    for (int y = std::max(0, int(top - b)); y < std::min(height, int(bottom + b)); ++y) for (int x = std::max(0, int(left - b)); x < std::min(width, int(right + b)); ++x) {
      const float dx = std::max({left + r - (x + 0.5f), x + 0.5f - (right - r), 0.0f}), dy = std::max({top + r - (y + 0.5f), y + 0.5f - (bottom - r), 0.0f});
      const float beyond = dx == 0 ? dy - r : dy == 0 ? dx - r : std::sqrt(dx * dx + dy * dy) - r, part = beyond / b;
      if (part < 1) blend(bits[size_t(y) * width + x], 0, uint32_t(255 * opacity * (part <= 0 ? 1 : (std::exp(-4.5f * part * part) - tail) / (1 - tail)) + 0.5f));
    }
  }

  Ink &ink;
  int width = 0, height = 0;
  float scale = 1;

private:
  std::vector<uint32_t> bits;
  struct { int left, top, right, bottom; } clipped{};

  struct Shape { // closed contours, in 1/64 pixels from the top left corner
    std::vector<FT_Vector> points;
    std::vector<std::remove_pointer_t<decltype(FT_Outline::tags)>> tags;
    std::vector<std::remove_pointer_t<decltype(FT_Outline::contours)>> ends;
    void add(FT_Vector p, bool curve = false) { points.push_back(p); tags.push_back(curve ? FT_CURVE_TAG_CUBIC : FT_CURVE_TAG_ON); }
    void close() { ends.push_back(decltype(ends)::value_type(points.size() - 1)); }
  };
  FT_Vector place(Spot p) const { return {FT_Pos(std::lround(p.x * scale * 64)), FT_Pos(std::lround(p.y * scale * 64))}; }
  void round(Shape &s, const Box &b, float radius, bool inside) const { // the inside goes the other way around, which leaves a hole
    const float r = std::max(0.0f, std::min({radius, b.w / 2, b.h / 2})), k = r * 0.44771525f;
    std::vector<Spot> p;
    if (r > 0) p = {{b.x + r, b.y}, {b.right() - r, b.y}, {b.right() - k, b.y}, {b.right(), b.y + k}, {b.right(), b.y + r}, {b.right(), b.bottom() - r},
      {b.right(), b.bottom() - k}, {b.right() - k, b.bottom()}, {b.right() - r, b.bottom()}, {b.x + r, b.bottom()}, {b.x + k, b.bottom()}, {b.x, b.bottom() - k},
      {b.x, b.bottom() - r}, {b.x, b.y + r}, {b.x, b.y + k}, {b.x + k, b.y}};
    else p = {{b.x, b.y}, {b.right(), b.y}, {b.right(), b.bottom()}, {b.x, b.bottom()}};
    const size_t n = p.size();
    for (size_t i = 0; i < n; ++i) { const size_t at = inside ? (n + 1 - i) % n : i; s.add(place(p[at]), r > 0 && at % 4 > 1); }
    s.close();
  }
  void write(Spot at, const std::wstring &s, const Type &t, Colour c) {
    const float y = (at.y + ink.ascent(t)) * scale * 64;
    for (const wchar_t one : s) {
      const Ink::Glyph &g = ink.glyph(t, one);
      if (g.shape.n_points) {
        const float x = at.x * scale * 64, by = t.size * scale * 64 / g.unit;
        FT_Outline o = g.shape;
        std::vector<FT_Vector> points(size_t(o.n_points));
        for (size_t i = 0; i < points.size(); ++i) points[i] = {FT_Pos(std::lround(x + o.points[i].x * by)), FT_Pos(std::lround(y - o.points[i].y * by))};
        o.points = points.data(); o.flags = 0;
        fill(o, c);
      }
      at.x += g.advance * t.size + t.spacing;
    }
  }
  static uint32_t part(uint32_t a, uint32_t b) { const uint32_t v = a * b + 128; return (v + (v >> 8)) >> 8; } // a * b / 255
  static void blend(uint32_t &to, Colour c, uint32_t alpha) {
    const uint32_t rest = 255 - alpha;
    to = (alpha + part(to >> 24, rest)) << 24 | (part(c >> 16 & 255, alpha) + part(to >> 16 & 255, rest)) << 16 |
         (part(c >> 8 & 255, alpha) + part(to >> 8 & 255, rest)) << 8 | (part(c & 255, alpha) + part(to & 255, rest));
  }
  void fill(Shape &s, Colour c) {
    FT_Outline o{};
    o.n_points = decltype(o.n_points)(s.points.size()); o.n_contours = decltype(o.n_contours)(s.ends.size());
    o.points = s.points.data(); o.tags = s.tags.data(); o.contours = s.ends.data();
    fill(o, c);
  }
  void fill(FT_Outline &o, Colour c) {
    struct Job { Canvas *canvas; Colour colour; } job{this, c};
    FT_Raster_Params p{};
    p.flags = FT_RASTER_FLAG_AA | FT_RASTER_FLAG_DIRECT | FT_RASTER_FLAG_CLIP;
    p.clip_box = {clipped.left, clipped.top, clipped.right, clipped.bottom};
    if (clipped.left >= clipped.right || clipped.top >= clipped.bottom) return;
    p.user = &job;
    p.gray_spans = [](int y, int count, const FT_Span *spans, void *user) {
      const Job &j = *static_cast<Job *>(user);
      Canvas &c = *j.canvas;
      if (y < c.clipped.top || y >= c.clipped.bottom) return;
      for (int i = 0; i < count; ++i) {
        const uint32_t alpha = part(j.colour >> 24, spans[i].coverage);
        for (int x = std::max<int>(spans[i].x, c.clipped.left), end = std::min(spans[i].x + spans[i].len, c.clipped.right); alpha && x < end; ++x)
          blend(c.bits[size_t(y) * c.width + x], j.colour, alpha);
      }
    };
    FT_Outline_Render(ink.library, &o, &p);
  }
};
