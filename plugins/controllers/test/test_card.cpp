// The menu's pages as pictures, with the same text as tools/fork-painter draws,
// so that tools/compare.py can put them side by side.
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <filesystem>
#include "check.h"
#include "json.h"
#include "menu_card.h"
#include "save_png.h"
#include "../../../tools/fork-painter/menus.h"

int main() {
  std::filesystem::create_directories(PICTURES);
  for (bool tv : {false, true}) {
    Ink ink(tv);
    MenuCard card(ink);
    Canvas c(ink);
    MenuPlace at;
    for (const SceneMenu &m : MENUS) for (int height : {1080, 1440, 2160, 400}) {
      MenuView v;
      v.title = wide(m.title); v.subtitle = wide(m.subtitle); v.footnote = wide(m.footnote);
      for (int i = 0; i < m.count; ++i) v.rows.push_back({wide(m.rows[i].label), wide(m.rows[i].value), m.rows[i].submenu, m.rows[i].checked});
      for (int i = 0; i < m.hintCount; ++i) v.hints.push_back({wide(m.hints[i].glyph), m.hints[i].color, wide(m.hints[i].text)});
      v.selected = m.selected; v.first = m.first; v.most = m.most; v.align = m.align;
      const Uint64 from = SDL_GetPerformanceCounter();
      check(card.paint(c, v, at, height), "draws");
      const double took = double(SDL_GetPerformanceCounter() - from) * 1000 / double(SDL_GetPerformanceFrequency());
      if (height == 1440) std::printf("%s %s took %.1f ms\n", tv ? "tv" : "desktop", m.file, took);
      check(c.height <= std::max(height, 811), "fits in the window");
      check(at.count == std::min(m.count, 8) && at.at(at.left + 5, at.top + 5) == m.first && at.at(at.left + 5, at.top + at.step + 5) == m.first + 1 && at.at(at.left - 5, at.top + 5) == -1, "knows where the rows are");
      if (m.count > 8) check(at.at(at.left + 5, at.top - 5) == -2 && at.at(at.left + 5, at.top + at.step * 8 + 1) == -3, "and the arrows");
      if (height > 400) savePng((std::string(PICTURES) + "/menu-" + (tv ? "tv-" : "desktop-") + m.file + "-" + std::to_string(height) + ".png").c_str(), c.pixels(), c.width, c.height);
      else check(c.height <= 400, "shrinks for a very small window");
    }
    MenuView none;
    check(!card.paint(c, none, at, 1080), "nothing without rows");
    check(card.notice(c, L"Gamepad mouse mode is on", L"Hold Start to turn it off", 1440), "a notice");
    savePng((std::string(PICTURES) + "/notice-" + (tv ? "tv" : "desktop") + ".png").c_str(), c.pixels(), c.width, c.height);
  }
  return finish("menu card");
}
