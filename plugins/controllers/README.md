# Controllers and In-Stream Menu

Several controllers at once, and a menu over the stream. They share one library, because only the controller half can keep button presses from the game while the menu is open.

## Controllers

- Up to 16 controllers, each as a separate player. Tsuki alone sends one.
- The [Gamepad UI](../gamepad-ui/README.md) has a page to set their order and turn single ones off. Streams follow it, whichever launcher they start from.
- A controller that is unplugged and comes back keeps its player number.

## In-stream menu

Opens with a controller shortcut or **Ctrl+Alt+Shift+O**, and works with controllers, keyboard, mouse and touch. The game gets nothing while it is open.

It can disconnect, end the session, press the Guide button, use a controller as a mouse, and show Tsuki's stats. It can also change the settings of our scaler and Timestamp Pacing during the stream. In streams started from our Gamepad UI, it can change bitrate, V-Sync and VRR too, which reconnects.

## Settings

| Setting | Default | |
|---|---|---|
| Use this plugin for controllers | On | |
| In-stream menu | On | When off, Start+Select+L1+R1 disconnects, as in Tsuki |
| Controller shortcut | Start+Select+L1+R1 | Or Start+Select, Hold Select or Hold Start. The default always works too |

## Known gaps

- **DualSense adaptive triggers, light bar, speaker and detailed haptics don't work** while it is on. Tsuki sends those straight to its built-in input.
- Only player one gets rumble, touchpad and gyro, because Tsuki doesn't pass them on for the others.
- If player one changes to another kind of controller, the game keeps seeing the first kind until the next stream.
- The menu can't change audio settings, and Tsuki's text stats stay on top of it.
- A real DualSense's touchpad and gyro haven't been tested.

## In the code

- `plugin.cpp` has the three plugins in this library: controllers, the menu's picture, and its keyboard and mouse input.
- `players.h` decides who is which player. `sdl_pads.h` reads the controllers.
- `menu.h`, `pages.h` and `menu_card.h` are what the menu does, what is in it, and how it looks.
- `ctest --test-dir build -R "players|controllers|menu"` runs the finished plugin with virtual controllers. Pictures of the menu go to `build/pictures`.
