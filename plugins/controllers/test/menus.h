#pragma once
// The menu pages that test_card.cpp draws, with the fork's labels
struct SceneRow { const char *label, *value; bool submenu, checked; };
struct SceneHint { const char *glyph; unsigned color; const char *text; };
struct SceneMenu {
  const char *file, *title, *subtitle, *footnote;
  SceneRow rows[14];
  int count, selected, first, most;
  bool align;
  SceneHint hints[3];
  int hintCount;
};
static const SceneMenu MENUS[] = {
  {"main", "Stream Menu", "Cyberpunk 2077", "", {{"Disconnect", "", false, false}, {"End Session", "", false, false}, {"Enable Mouse Mode", "", false, false},
    {"Press Guide Button", "", false, false}, {"Advanced", "", true, false}}, 5, 0, 0, 8, false, {{"A", 0xff6cc24a, "Select"}, {"B", 0xffe0443e, "Resume"}}, 2},
  {"settings", "Change Settings", "", "Changes apply now and are saved for later streams.", {{"Timestamp Pacing", "On", false, false}, {"Downscaling", "Bicubic", true, false},
    {"FSR1 Upscaling", "On", false, false}, {"FSR1 Sharpness", "20%", true, false}, {"MAKO Upscaling", "Off", false, false}, {"Dithering", "High", true, false}, {"Blue Noise Grain", "Light", true, false},
    {"Debanding", "Off", true, false}, {"Bitrate", "80 Mbps", true, false}, {"V-Sync", "On", true, false}}, 10, 3, 1, 8, true, {{"Enter", 0xffa7aebd, "Select"}, {"Backspace", 0xffa7aebd, "Back"}}, 2},
  {"choices", "Dithering", "", "", {{"Off", "", false, false}, {"Fast", "", false, false}, {"Balanced", "", false, false}, {"High", "", false, true}, {"Highest Quality", "", false, false}},
    5, 3, 0, 8, true, {{"\xe2\x9c\x95", 0xff7cb2e8, "Select"}, {"\xe2\x97\x8b", 0xffe8697d, "Back"}}, 2},
};
