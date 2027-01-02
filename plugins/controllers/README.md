# Controllers and In-Stream Menu

Several controllers at once, and a menu over the stream. They share one library, because only the controller half can keep button presses from the game while the menu is open.

## Controllers

- Up to 16 controllers, each as a separate player. Tsuki alone sends one.
- The [Gamepad UI](../gamepad-ui/README.md) has a page to set their order and turn single ones off. Streams follow it, whichever launcher they start from.
- A controller that is unplugged and comes back keeps its player number.

## In-stream menu

Opens with a controller shortcut or **Ctrl+Alt+Shift+O**, and works with controllers, keyboard, mouse and touch. The game gets nothing while it is open.

It can disconnect, end the session, press the Guide button, use a controller as a mouse, and show Tsuki's stats. It can also change the settings of our scaler and Timestamp Pacing during the stream, and those of Picture Effects for the Sandbox. Without the sandbox, the last only change with the next stream. In streams started from our Gamepad UI, it can change bitrate, V-Sync and VRR too, which reconnects and is saved for that game.

A line in the menu says what became of a change: whether it was saved, only applies to this stream or the next one, or wasn't made. If it can't tell, it says so and doesn't try again by itself.

## Settings

| Setting | Default | |
|---|---|---|
| Use this plugin for controllers | On | |
| In-stream menu | On | When off, Start+Select+L1+R1 disconnects, as in Tsuki |
| Controller shortcut | Start+Select+L1+R1 | Or Start+Select, Hold Select or Hold Start. The default always works too |
| Style | Automatic | Follows the launcher Tsuki starts with, or Desktop or TV |
| Menu shortcut in Tsuki's sandbox | Start+Select+L1+R1 | Or one of the others, or Only Start+Y |

## Known gaps

- **In Tsuki's sandbox,** see also the [main README](../../README.md#tsukis-sandbox):
  - Tsuki opens the menu, with Start+Y. So the shortcut presses that for you. The other controllers can open it too. Tsuki 1.0.8 asks you about that first. Hold Start+Select+L1+R1 for 1.5 seconds to disconnect.
  - The menu sends Tsuki one change at a time. When Tsuki asks you about it, a controller can't use the menu until you answer, or for 30 seconds.
  - The shortcut goes back in the menu, like B, instead of closing it.
  - The menu can't press the Guide button, turn mouse mode on or change VRR. Tsuki's controls do, with Start+Select+X. Tsuki also handles holding Start for mouse mode.
  - It can't set the bitrate back to Automatic, because Tsuki would stream at 8 Mbps. The Gamepad UI can.
  - It can't tell whether the stream is enlarged or LS1 is there, so it always offers all the upscalers.
  - Touchpad, gyro and battery only work for controllers you share, and Tsuki only offers that for those with a serial number.
- **DualSense adaptive triggers, light bar, speaker and detailed haptics don't work** while it is on. Tsuki sends those straight to its built-in input.
- Only player one gets rumble, touchpad and gyro, because Tsuki doesn't pass them on for the others.
- If player one changes to another kind of controller, the game keeps seeing the first kind until the next stream.
- The menu can't change audio settings, and Tsuki's text stats stay on top of it.
- A real DualSense's touchpad and gyro haven't been tested.

## Files

| File or folder | What it does |
|---|---|
| `plugin.cpp` | The four plugins in this library: controllers, the menu's picture, its keyboard and mouse input, and what it asks of Tsuki in the sandbox |
| `source.h`, `controllers.h` | The controller half: what Tsuki calls, and what goes to the game and back |
| `players.h` | Decides who is which player |
| `sdl_pads.h` | Reads the controllers with SDL2 |
| `hands.h` | The buttons that open the menu, and using a controller as a mouse |
| `knock.h` | Turns the shortcut into Start+Y in the sandbox |
| `menu.h`, `pages.h`, `menu_card.h` | What the menu does, what is in it, and how it looks |
| `replacement.cpp`, `no_menu.h` | The controller half alone, for `TSUKI_REPLACEMENTS` in the top `CMakeLists.txt`. The normal build doesn't use them |
| `*.json` | Tell Tsuki about the plugins, their settings and what the menu may ask for |
| `CMakeLists.txt` | Builds the plugin and the tests |
| `test` | The tests, with virtual controllers and stand-ins for Tsuki and the other plugins |

## Build and install by hand

Set up the tools and get the source as the [main README](../../README.md#build) says. Then build only this plugin, in the repository's folder:

```bash
cmake -S . -B build
cmake --build build --target core.controller-source.xanderfrangos.pads
```

`build/out/controllers/core-plugins` then has the library, `core.controller-source.xanderfrangos.pads.dll` or `.so`, and six JSON files. Close Tsuki and copy them into the `core-plugins` folder next to `tsuki`:

```powershell
Copy-Item build\out\controllers\* C:\Tsuki -Recurse -Force     # Windows
```
```bash
cp -R build/out/controllers/. ~/Tsuki/                       # Linux
```

To remove it, delete the same files from `core-plugins`.

## Test

`ctest --test-dir build -R "players|controllers|menu"` runs the finished plugin with virtual controllers. Pictures of the menu go to `build/pictures`.
