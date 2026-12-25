# Gamepad UI

A launcher for controllers and TVs, with the look of the fork's Gamepad UI. `core.launcher-ui.xanderfrangos.gamepad`.

`install.ps1 -Launcher gamepad` starts Tsuki with it, and `-Launcher tsuki` switches back. For Linux and SteamOS, see [linux/README.md](../../linux/README.md).

## What is in it

- **PCs:** status, address, finding PCs on the network, adding one by address, pairing, waking, sleep, renaming, details, network test and removing.
- **Games:** box art, smooth blurred backdrop, running marker, play, resume, quit, hide, and starting a game when its PC opens.
- **Settings** for all PCs, one PC or one game. Rows that differ from the level above say so, and X puts them back.
- **Plugin settings** as sections of the settings page: Timestamp pacing, scaling and picture, audio buffer, controllers, graphs and the in-stream menu with its shortcut. A section only shows while that plugin is installed.
- **Plugins:** Installed, Available, Core and Repositories, with everything Tsuki's plugin page can do.
- **Controllers:** order, on/off, Identify and battery. The row of the controller you press lights up. The page needs the Controllers plugin, which follows this list in streams.
- **PyroWave calibration**, in Settings when PyroWave is the codec.
- **Commands:** `Moonlight7.exe pair [PC]`, `start <PC> <game>` and `quit <PC>`. With `--search` instead of a PC, you pick one from the list.
- An update notice, the menu shortcut while a stream starts, and button hints that match the controller and the focused control.

| Controller | Keyboard | Does |
| --- | --- | --- |
| A | Enter | Select |
| B | Esc | Back |
| X | Menu | Options, or back to the level above in settings |
| Y | F2 | Settings for all PCs |
| L1 / R1 | Page Up / Page Down | Two rows up or down, next section or next page |
| | F1, F5, F11 | Help, look for PCs, full screen |

Settings for one PC or one game are in the X menu.

## Where settings are kept

- **All PCs and one PC:** where Tsuki's launcher keeps them, so both launchers share them. Tsuki has no real global level. A change for all PCs also goes to each PC that had the same value before.
- **Plugins:** the same place as Tsuki's plugin page.
- **One game, and controller order:** `xanderfrangos` beside Tsuki's plugin data. Only the Gamepad UI uses settings per game.

## Differences from Tsuki's launcher

- English only. The Language row in Settings is for Tsuki's launcher.
- Always starts in full screen, so the rows for the launcher's window are left out.
- *Play a test clip* in Settings takes the place of Test mode.

## The helper

`helper/` is a small DLL with the fork's blur and gradient code. It also reads controllers, so holding a direction repeats, B cancels while a game starts, and the Controllers page works. `install.ps1` puts it in `UI\qml\XanderFrangos\Gamepad`.

If it doesn't load, the launcher still works with a simpler backdrop, but without the Controllers page, repeating and settings per game. It has to be built with the Qt version Tsuki uses.

The Steam Controller (2026) works in streams, but isn't in the Controllers list yet.

## How it is built

`build.ps1` packs `qml/` into one file with Qt's `rcc`, together with Tsuki's launcher sources from `..\Tsuki\ui\windows`, and builds the helper with Visual Studio's compiler. It needs Qt 6, set with `build.ps1 -Qt <folder>`. Without Qt this plugin is skipped.

## Checks

`test.ps1` runs all of these except the pictures.

- Tsuki's launcher program loads it with `--smoke-test`.
- `test/tst_gamepad.qml` uses every page with a controller against a made-up backend, with and without the helper. It compares the stream options with Tsuki's launcher, and presses hundreds of random buttons to check that nothing gets stuck.
- `helper-test` checks the pictures the helper makes, the controller list and the saved files.
- `test/run.ps1 -Pictures` opens a window for about 15 seconds and saves pictures of the pages to `build/pictures`, some of them from 720p to 4K.

**Not tested:** a real game PC, installing plugins from a real repository, a real calibration, and pressing buttons on a real controller.

## Sources

- Look, sizes and icons: the fork at `3d9f1f65`, `app/gui` and `app/res`. `helper/fork` is the fork's code for blur, gradients and dithering
- Fonts: Sora and Figtree, under the Open Font License in `qml/fonts`
