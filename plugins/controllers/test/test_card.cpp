// The menu's pages as pictures, in both styles
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <filesystem>
#include "check.h"
#include "json.h"
#include "menu_card.h"
#include "save_png.h"
#include "menus.h"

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
    { // a note in place of the footnote, and while Tsuki has the controller
      const SceneMenu &m = MENUS[1];
      MenuView v;
      v.title = wide(m.title); v.subtitle = L"V-Sync"; v.align = true; v.hints = {{L"A", 0xff6cc24a, L"Select"}, {L"B", 0xffe0443e, L"Back"}};
      v.footnote = L"V-Sync and bitrate reconnect the stream. Tsuki asks you before it does that. For VRR, close this menu and press Start+Select+X.";
      for (int i = 0; i < 4; ++i) v.rows.push_back({wide(m.rows[i].label), wide(m.rows[i].value), m.rows[i].submenu, false});
      check(card.paint(c, v, at, 1440), "draws"); const int height = c.height;
      savePng((std::string(PICTURES) + "/menu-" + (tv ? "tv" : "desktop") + "-footnote.png").c_str(), c.pixels(), c.width, c.height);
      v.note = L"Applied and saved."; check(card.paint(c, v, at, 1440) && c.height == height, "a note doesn't move the card");
      savePng((std::string(PICTURES) + "/menu-" + (tv ? "tv" : "desktop") + "-note.png").c_str(), c.pixels(), c.width, c.height);
      v.note = L"Waiting for Tsuki..."; v.away = true; check(card.paint(c, v, at, 1440) && c.height == height, "nor does waiting");
      savePng((std::string(PICTURES) + "/menu-" + (tv ? "tv" : "desktop") + "-waiting.png").c_str(), c.pixels(), c.width, c.height);
    }
    MenuView none;
    check(!card.paint(c, none, at, 1080), "nothing without rows");
    check(card.notice(c, L"Gamepad mouse mode is on", L"Hold Start to turn it off", 1440), "a notice");
    savePng((std::string(PICTURES) + "/notice-" + (tv ? "tv" : "desktop") + ".png").c_str(), c.pixels(), c.width, c.height);
  }
  return finish("menu card");
}
