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

Settings for PCs and plugins are the ones Tsuki's launcher uses. A change for all PCs also goes to each PC that had the same value before. The controller order is only used by our plugins.

**Settings for one game** are kept by Tsuki, which uses them with or without its sandbox and from either launcher. Bitrate, V-Sync and VRR changed in the in-stream menu go there too. Older versions of the Gamepad UI had a file for these. Without the sandbox, each game's old settings are copied to Tsuki once, when you start the game or open its settings, unless Tsuki already has some.

**If a plugin can't work,** its row says why, such as when only one half of the upscalers is on, or when you still have to choose the plugin for the pacing. The upscalers are two plugins for Tsuki, but have one switch here.

**Interface size,** under Interface, makes everything in the launcher smaller or larger, from 80% to 150%. It applies right away. The menu and graphs over a stream keep their size.

## Known gaps

- **In Tsuki's sandbox,** Tsuki asks before it wakes or forgets a PC, and before it shares a controller's touchpad, gyro and battery. The Controllers page only knows what kind each controller is, without names, battery or a way to find one. The settings and the Plugins page show what is saved for each plugin, and open Tsuki's window to change it. To install or choose plugins, or to give the upscalers a graphics card, they switch to Tsuki's launcher, as F10 does. Tsuki doesn't tell the Gamepad UI what was chosen there. See the [main README](../../README.md#tsukis-sandbox).
- **Automatic bitrate for a game on a PC with a fixed one** is saved as the recommended number, because Tsuki would stream at 8 Mbps otherwise. It follows changes to the game's settings, but not later ones to the PC's resolution, frame rate or codec. Choose Automatic again after those.
- Tsuki's launcher doesn't adjust an automatic bitrate to the resolution, frame rate or codec that are set for a game. The Gamepad UI does.
- English only.
- Always starts in full screen.
- Without its helper, it has a simpler backdrop, no Controllers page and no interface size. Older versions of Tsuki then have no settings for single games either. The helper doesn't load if it was built with a newer Qt than Tsuki uses.
- Installing plugins from a real repository and a real PyroWave calibration haven't been tested.

## Files

| File or folder | What it does |
|---|---|
| `qml/Main.qml` | The launcher starts here |
| `qml/*Page.qml`, `Calibration.qml` | The pages for settings, plugins, controllers and PyroWave calibration |
| `qml/StreamOptions.qml`, `Scopes.qml`, `SettingsRows.qml` | The stream settings, whether they are for all PCs, one PC or one game, and their rows |
| `qml/SharedPads.qml` | The controllers on the Controllers page in Tsuki's sandbox |
| `qml/PluginStore.qml`, `PluginRows.qml`, `OwnParts.qml` | Talk to Tsuki's plugin manager, and show plugin settings |
| `qml/TsukiPlugins.qml` | The Plugins page in Tsuki's sandbox |
| The rest of `qml` | Cards, buttons, dialogs and text entry. `Theme.qml` has the colors and sizes, `art` the icons |
| `helper` | A small Qt library that reads controllers, saves files and draws the blurred backdrop. `helper/fork` is the fork's drawing code, see [its README](helper/fork/README.md) |
| `launcher-ui.json` | Tells Tsuki to start with this launcher |
| `CMakeLists.txt` | Packs `qml` into one file with parts of Tsuki's launcher, so both start streams with the same options |
| `test` | The tests, with a made-up Tsuki |

## Build and install by hand

Set up the tools, including Qt, and get the source as the [main README](../../README.md#build) says. Then build only this plugin, in the repository's folder:

```bash
cmake -S . -B build
cmake --build build --target gamepad-ui gamepad-helper            # Windows
cmake --build build --target gamepad-ui xanderfrangos-gamepad     # Linux
```

`build/out/gamepad-ui` then has these files. Close Tsuki, keep a copy of Tsuki's `launcher-ui.json`, and copy them into the folder with `tsuki`:

| | Windows | Linux |
|---|---|---|
| The launcher (`.rcc`) and `launcher-ui.json` | `UI\core-plugins` | `core-plugins` |
| The helper and `qmldir` | `UI\qml\XanderFrangos\Gamepad` | `XanderFrangos/Gamepad` |

```powershell
Copy-Item C:\Tsuki\UI\core-plugins\launcher-ui.json C:\Tsuki\UI\core-plugins\launcher-ui.json.tsuki     # Windows, only the first time
Copy-Item build\out\gamepad-ui\* C:\Tsuki -Recurse -Force
```
```bash
cp -n ~/Tsuki/core-plugins/launcher-ui.json ~/Tsuki/core-plugins/launcher-ui.json.tsuki                 # Linux
cp -R build/out/gamepad-ui/. ~/Tsuki/
```

To go back to Tsuki's launcher, rename `launcher-ui.json.tsuki` to `launcher-ui.json`. You can then delete the other files.

## Test

- `ctest --test-dir build -R "launcher|helper"` goes through every page with a made-up game PC, with and without the helper. It also checks that nothing is cut off at different interface sizes and screen shapes.
- `cmake --build build --target launcher-pictures` opens a window for about 15 seconds and saves pictures of the pages to `build/pictures`.
