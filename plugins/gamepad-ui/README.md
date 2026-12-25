# Gamepad UI

A launcher for controllers and TVs, with the look of the fork's Gamepad UI. `core.launcher-ui.gamepad`.

This is a first slice, not the full Gamepad UI. It replaces Tsuki's launcher while it is installed, and `install.ps1 gamepad-ui -Remove` puts Tsuki's back.

## What works

- **PCs:** list with status, finding PCs on the network, adding one by address with a controller, pairing, waking, removing.
- **Games:** box art, blurred backdrop, running marker, play, resume, quit, hide, and starting a game when its PC opens.
- **Stream settings** for each PC. Both launchers share them, and streams start with the same options as from Tsuki's launcher.
- **Plugins** opens Tsuki's plugin settings window.
- **Button hints** match the controller in use. Keyboard, mouse and touch work too.

| Controller | Keyboard | Does |
| --- | --- | --- |
| A | Enter | Select |
| B | Esc | Back |
| X | Menu | Options |
| Y | F2 | Stream settings |
| L1 / R1 | Page Up / Page Down | Two rows up or down |
| | F5, F11 | Look for PCs, full screen |

## Known gaps

- Settings without a row here, such as the decoder, mouse options and PyroWave packet speed, keep what was saved in Tsuki's launcher. Changing them needs that launcher.
- No settings per game, calibration, host details, putting a PC to sleep, language choice or update notice.
- Starting it with a command, such as `Moonlight7.exe start <PC> <game>`, is refused with an error.
- Holding a direction moves once. Tsuki only tells a launcher when a button goes down.
- No controller battery or count. Tsuki doesn't pass them to a launcher.
- While a game is starting, only Esc cancels. Tsuki stops reading controllers for the launcher at that point.
- Dark gradients can show faint bands. The fork smooths them with native code, which a launcher can't include.

## How it is built

`build.ps1` packs `qml/` into one file with Qt's `rcc`, together with Tsuki's launcher sources from `..\Tsuki\ui\windows`. `StreamOptions.qml` uses Tsuki's settings rows from there, so it follows changes in Tsuki after a rebuild. It needs Qt 6, set with `build.ps1 -Qt <folder>`. Without Qt this plugin is skipped.

## Checks

- `test.ps1` loads it in Tsuki's launcher program with `--smoke-test`, then runs `test/tst_gamepad.qml`. That uses every page with a controller against a made-up backend, and compares the stream options with Tsuki's launcher for five sets of settings.
- `test/run.ps1 -Pictures` opens a window for ten seconds and saves pictures to `build/pictures`.
- Not tested: a real PC, and a physical controller.

## Sources

- Look, sizes and icons: the fork at `3d9f1f65`, `app/gui` and `app/res`
- Fonts: Sora and Figtree, under the Open Font License in `qml/fonts`
