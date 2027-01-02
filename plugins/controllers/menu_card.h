#pragma once
// Draws the in-stream menu as the fork does (paintGamepadMenu in its
// overlaypainter.cpp), in the Desktop and the Gamepad UI style.
#include <cwctype>
#include "canvas.h"

struct MenuRow { std::wstring label, value; bool submenu = false, checked = false; };
struct MenuHint { std::wstring glyph; Colour color; std::wstring text; };
struct MenuView {
  std::wstring title, subtitle, footnote, note; // the note takes the place of the footnote
  std::vector<MenuRow> rows;
  std::vector<MenuHint> hints;
  int selected = 0, first = 0, most = 8; // rows, and how many fit
  bool align = false;                    // settings: labels left and values right
  bool away = false;                     // no button does anything now. The hints only keep their room
};
// Where the rows ended up in the image, in pixels, for a pointer
struct MenuPlace {
  float left = 0, right = 0, top = 0, row = 0, step = 0;
  int first = 0, count = 0, all = 0;
  // The row at this spot, or -1. -2 and -3 are the arrows for more above and below.
  int at(float x, float y) const {
    if (x < left || x >= right || !count) return -1;
    if (y < top) return first > 0 && y >= top - row ? -2 : -1;
    const int i = int((y - top) / step);
    if (i >= count) return first + count < all && y < top + count * step + row ? -3 : -1;
    return (y - top) - i * step < row ? first + i : -1;
  }
};

class MenuCard {
public:
  explicit MenuCard(Ink &ink) : ink(ink) {}

  bool paint(Canvas &c, const MenuView &m, MenuPlace &place, int windowHeight) {
    float scale = std::clamp(windowHeight / 1080.0f, 0.75f, 3.0f);
    if (m.rows.empty() || windowHeight < 1) return false;
    Plan p = measure(m, scale);
    if (p.height > windowHeight) p = measure(m, scale *= windowHeight / p.height); // a very small window
    if (!c.begin(int(std::lround(p.width)), int(std::lround(p.height)), 1)) return false;
    draw(c, m, p, scale, place);
    return c.end();
  }
  // A line or two at the edge of the picture, for as long as something is on
  bool notice(Canvas &c, const std::wstring &title, const std::wstring &text, int windowHeight) {
    const float s = std::clamp(windowHeight / 1080.0f, 0.75f, 3.0f), pad = 16 * s, room = 24 * s;
    const Type first = type(19 * s, 500), second = type(15 * s, 400);
    const float w = std::max(ink.width(title, first), ink.width(text, second)) + pad * 2, h = ink.height(first) + ink.height(second) + 4 * s + pad * 2;
    if (!c.begin(int(std::lround(w + room * 2)), int(std::lround(h + room * 2)), 1)) return false;
    const Look &l = look();
    const Box card{room, room, w, h};
    const float radius = std::min(l.cardRadius, 14.0f) * s;
    c.shadow(card, radius, 20 * s, 4 * s, 0.6f);
    c.box(card, radius, l.surface);
    c.outline(card.grown(-0.5f), radius, 1, l.edge);
    c.text({card.x + pad, card.y + pad, w, ink.height(first)}, title, first, l.item);
    c.text({card.x + pad, card.y + pad + ink.height(first) + 4 * s, w, ink.height(second)}, text, second, l.value);
    return c.end();
  }

private:
  Ink &ink;
  struct Look {
    Colour surface, edge, title, item, picked, value, outline, highlight, hintFill, hint;
    float cardRadius, itemRadius, spacing;
    bool ring;
  };
  static constexpr Colour ACCENT = 0xff8aa4ff, GLOW = 0x478aa4ff;
  const Look &look() const {
    static const Look tv = {0xf51e2331, 0x0fffffff, ACCENT, 0xffeef1f6, 0xff0b0d12, 0xffa7aebd, 0xff2b3142, ACCENT, 0xff1e2331, 0xffeef1f6, 24, 14, 14, true};
    static const Look desktop = {0xf2424242, 0x14ffffff, 0xb3ffffff, 0xffffffff, 0xffffffff, 0xb3ffffff, 0, 0x1fffffff, 0, 0xb3ffffff, 4, 2, 6, false};
    return ink.tv ? tv : desktop;
  }
  static Type type(float size, int weight, float spacing = 0, bool display = false) { return {std::max(1.0f, std::round(size)), weight, spacing, display}; }
  struct Plan {
    Type title, subtitle, item, value, hint, glyph;
    float width, height, cardWidth, cardHeight, margin, mark, footnote, glyphTall, hintsWide, inset;
    int first, count;
    bool scrolls;
    std::vector<float> glyphWide, hintWide;
  };
  static std::wstring capitals(std::wstring s) {
#ifdef _WIN32
    if (!s.empty()) CharUpperBuffW(&s[0], DWORD(s.size()));
#else
    for (wchar_t &c : s) c = wchar_t(std::towupper(std::wint_t(c)));
#endif
    return s;
  }

  Plan measure(const MenuView &m, float s) {
    const Look &l = look();
    Plan p;
    p.title = type(15 * s, 600, 1.5f * s); p.subtitle = type(26 * s, 600, 0, ink.tv);
    p.item = type(21 * s, 500); p.value = type(19 * s, 400); p.hint = type(14 * s, 400); p.glyph = type(13 * s, 700);
    p.margin = 24 * s;
    p.first = std::clamp(m.first, 0, int(m.rows.size()) - 1);
    p.count = std::min(int(m.rows.size()) - p.first, std::max(1, m.most));
    p.scrolls = p.count < int(m.rows.size());
    p.inset = l.ring ? 10 * s : 0; // room for the ring around the selected row
    p.mark = 0; // every row keeps room for a mark if any row has one
    for (const MenuRow &r : m.rows) if (r.submenu || r.checked) p.mark = 28 * s;
    p.glyphTall = std::round(ink.height(p.hint) * 1.5f);
    p.hintsWide = 0;
    for (const MenuHint &h : m.hints) {
      p.glyphWide.push_back(std::max(p.glyphTall, std::round(ink.width(h.glyph, p.glyph) + p.glyphTall * 0.8f)));
      p.hintWide.push_back(ink.width(h.text, p.hint));
      p.hintsWide += p.glyphWide.back() + 10 * s + p.hintWide.back() + (p.glyphWide.size() > 1 ? 28 * s : 0);
    }
    float wide = std::max({ink.width(capitals(m.title), p.title), p.hintsWide, std::min(ink.width(m.subtitle, p.subtitle), 560 * s)});
    for (const MenuRow &r : m.rows)
      wide = std::max(wide, ink.width(r.label, p.item) + 40 * s + (!m.align ? p.mark * 2 : p.mark + (r.value.empty() ? 0 : 32 * s + ink.width(r.value, p.value))));
    p.cardWidth = std::max(wide + 56 * s + p.inset * 2, (m.align ? 480 : 420) * s);
    p.footnote = 0; // the taller of the two, so that the card doesn't move when a note comes and goes
    for (const std::wstring *text : {&m.footnote, &m.note}) if (!text->empty()) p.footnote = std::max(p.footnote, ink.wrapped(*text, p.hint, p.cardWidth - 56 * s));
    p.cardHeight = 56 * s + p.inset + ink.height(p.title) + 20 * s + 52 * s * p.count + l.spacing * s * (p.count - 1);
    if (!m.subtitle.empty()) p.cardHeight += 6 * s + ink.height(p.subtitle);
    if (p.scrolls) p.cardHeight += 48 * s;
    if (p.footnote > 0) p.cardHeight += 18 * s + p.footnote;
    if (!m.hints.empty()) p.cardHeight += 22 * s + p.glyphTall;
    p.width = p.cardWidth + p.margin * 2; p.height = p.cardHeight + p.margin * 2;
    return p;
  }

  enum Mark { Right, Up, Down, Check };
  static void mark(Canvas &c, Mark which, Spot at, float s, Colour color) { // as strokes, so they look the same in any typeface
    const float h = 7 * s;
    std::vector<Spot> p = which == Right ? std::vector<Spot>{{-h / 2, -h}, {h / 2, 0}, {-h / 2, h}} : which == Up ? std::vector<Spot>{{-h, h / 2}, {0, -h / 2}, {h, h / 2}} :
                          which == Down ? std::vector<Spot>{{-h, -h / 2}, {0, h / 2}, {h, -h / 2}} : std::vector<Spot>{{-h, 0}, {-h / 3, h * 2 / 3}, {h, -h * 2 / 3}};
    for (Spot &q : p) { q.x += at.x; q.y += at.y; }
    c.lines(p, std::max(1.0f, 2.5f * s), color, true);
  }

  void draw(Canvas &c, const MenuView &m, const Plan &p, float s, MenuPlace &place) {
    const Look &l = look();
    const Box card{p.margin, p.margin, p.cardWidth, p.cardHeight};
    const float radius = l.cardRadius * s, itemRadius = l.itemRadius * s;
    c.shadow(card, radius, 20 * s, 4 * s, 0.6f);
    c.box(card, radius, l.surface);
    c.outline(card.grown(-0.5f), radius, 1, l.edge);
    const Box in{card.x + 28 * s, card.y, card.w - 56 * s, card.h};
    float y = card.y + 28 * s;
    c.text({in.x, y, in.w, ink.height(p.title)}, capitals(m.title), p.title, l.title, Align::Centre);
    y += ink.height(p.title);
    if (!m.subtitle.empty()) {
      y += 6 * s;
      const bool fits = ink.width(m.subtitle, p.subtitle) <= in.w;
      c.text({in.x, y, in.w, ink.height(p.subtitle)}, m.subtitle, p.subtitle, l.item, fits ? Align::Centre : Align::Left, !fits);
      y += ink.height(p.subtitle);
    }
    y += 20 * s;
    if (p.scrolls) {
      if (p.first > 0) mark(c, Up, {in.centre(), y + 12 * s}, s, l.value);
      y += 24 * s;
    }
    place = {in.x + p.inset, in.right() - p.inset, y, 52 * s, (52 + l.spacing) * s, p.first, p.count, int(m.rows.size())};
    for (int i = p.first; i < p.first + p.count; ++i) {
      const MenuRow &r = m.rows[size_t(i)];
      const bool picked = i == m.selected;
      const Box row{in.x + p.inset, y, in.w - p.inset * 2, 52 * s};
      if (picked) {
        c.box(row, itemRadius, l.highlight);
        if (l.ring) {
          c.outline(row.grown(7 * s), itemRadius + 7 * s, 6 * s, GLOW);
          c.outline(row.grown(2.5f * s), itemRadius + 2.5f * s, 3 * s, ACCENT);
        }
      } else if (l.outline) c.outline(row.grown(-s), itemRadius, 2 * s, l.outline);
      const Colour text = picked ? l.picked : l.item;
      const Box line{row.x + 20 * s, row.y, row.w - 40 * s, row.h};
      if (r.submenu || r.checked) mark(c, r.submenu ? Right : Check, {line.right() - 7 * s, line.middle()}, s, text);
      if (m.align) {
        const float taken = r.value.empty() ? 0 : ink.width(r.value, p.value) + 32 * s;
        const Box all{line.x, line.y, line.w - p.mark, line.h};
        c.text(all, r.value, p.value, picked ? l.picked : l.value, Align::Right);
        c.text({all.x, all.y, all.w - taken, all.h}, r.label, p.item, text, Align::Left, true);
      } else c.text(line, r.label, p.item, text, Align::Centre);
      y += (52 + l.spacing) * s;
    }
    y -= l.spacing * s;
    if (p.scrolls) {
      if (p.first + p.count < int(m.rows.size())) mark(c, Down, {in.centre(), y + 12 * s}, s, l.value);
      y += 24 * s;
    }
    if (p.footnote > 0) {
      y += 18 * s;
      c.paragraph({in.x, y, in.w, p.footnote}, m.note.empty() ? m.footnote : m.note, p.hint, m.note.empty() ? l.hint : l.item);
      y += p.footnote;
    }
    if (m.hints.empty() || m.away) return;
    y += 22 * s;
    float x = in.x + (in.w - p.hintsWide) / 2;
    const float thick = std::max(1.0f, 2 * s);
    for (size_t i = 0; i < m.hints.size(); ++i) {
      const MenuHint &h = m.hints[i];
      const Box key{x, y, p.glyphWide[i], p.glyphTall};
      const float r = (p.glyphTall - thick) / 2;
      if (l.hintFill) c.box(key.grown(-thick / 2), r, l.hintFill);
      c.outline(key.grown(-thick / 2), r, thick, h.color);
      c.text(key, h.glyph, p.glyph, h.color, Align::Centre);
      x += key.w + 10 * s;
      c.text({x, y, p.hintWide[i], p.glyphTall}, h.text, p.hint, l.hint);
      x += p.hintWide[i] + 28 * s;
    }
  }
};
