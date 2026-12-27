# Gamepad UI

A launcher for controllers and TVs, with the look of the fork's Gamepad UI. The [main README](../../README.md#install) says how to start Tsuki with it, and how to switch back.

It does what Tsuki's launcher does, and adds:
- Settings for single games
- A page to set the order of controllers, with our [Controllers](../controllers/README.md) plugin
- Our plugins' settings as part of the settings page

| Controller | Keyboard | Does |
| --- | --- | --- |
| A | Enter | Select |
| B | Esc | Back |
| X | Menu | Options, with the settings for one PC or game. In settings: back to the level above |
| Y | F2 | Settings for all PCs |
| L1 / R1 | Page Up / Page Down | Two rows up or down, next section or next page |
| | F1, F5, F11 | Help, look for PCs, full screen |

## Settings

Settings for PCs and plugins are the ones Tsuki's launcher uses. A change for all PCs also goes to each PC that had the same value before. Settings for single games and the controller order are only used by our plugins.

## Known gaps

- English only.
- Always starts in full screen.
- Without its helper, it has a simpler backdrop, no Controllers page and no settings for single games. The helper doesn't load if it was built with a newer Qt than Tsuki uses.
- Installing plugins from a real repository and a real PyroWave calibration haven't been tested.

## In the code

- `qml` is the launcher, starting with `Main.qml`. CMake packs it into one file with parts of Tsuki's launcher, so both start streams with the same options.
- `helper` is a small Qt library that reads controllers, saves files and draws the blurred backdrop. The drawing is from the fork, see [helper/fork](helper/fork/README.md).
- `ctest --test-dir build -R "launcher|helper"` goes through every page with a made-up game PC, with and without the helper.
- `cmake --build build --target launcher-pictures` opens a window for about 15 seconds and saves pictures of the pages to `build/pictures`.
