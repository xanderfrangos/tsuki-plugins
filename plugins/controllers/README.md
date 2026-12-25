# Controllers and In-Stream Menu

Several controllers at once in Tsuki, the Steam Controller (2026), and a menu over the stream. They share one library, because only the controller half can keep button presses from the game while the menu is open.

## Controllers

`core.controller-source.xanderfrangos.pads`

- **Up to 16 controllers**, each as a separate player. Tsuki alone sends one.
- **Order:** PlayStation, Nintendo and Steam first, first connected first, or first to press a button. A player keeps the same place when a controller is unplugged and comes back.
- **Leave out** one kind of controller. *Xbox, while another kind is connected* is for handhelds, whose built-in controls count as an Xbox controller.
- **All play as player one:** combines every controller. The stick pushed further wins, as in the fork. Rumble goes to the controller in use.
- **Steam Controller (2026)** over USB, the wireless puck or Bluetooth, with the fork's driver.
- Rumble, trigger rumble, touchpad, gyro, battery, paddles and the Guide button.

## In-Stream Menu

`core.video-draw.xanderfrangos.moonlight-menu` and `core.desktop-input.xanderfrangos.moonlight-menu`

- Opens with **Start+Select+L1+R1** or **Ctrl+Alt+O**. Works with controllers, the keyboard and the mouse.
- Stats, performance graphs, full screen, minimize, mouse mode, press Guide and disconnect.
- The game gets nothing while it is open. A button still held when it closes stays hidden until it is let go.
- With the menu turned off, those four buttons disconnect, as in Tsuki.
- Opening it takes about 3 ms of drawing at 1080p, and nothing after that until the selection moves.

## Known gaps

- It takes the place of Tsuki's controller input. **DualSense adaptive triggers, light bar, speaker and detailed haptics don't work** while it is on, because Tsuki sends those straight to its built-in input.
- Tsuki only passes rumble, touch and gyro for **player one**. Other players get buttons, sticks, triggers and battery.
- Steam Controller grip sensing, stick touch and pad haptics only reach a game PC over Tsuki's extended connection. Sunshine gets buttons, paddles, trackpads, gyro and rumble.
- Tsuki tells the game PC what kind of controller player one is once per stream. Swapping to a different kind works, but the game keeps seeing the first one.
- No live controller list, so no picking single controllers and no Identify. Tsuki's plugin settings can't show one.
- A stream starts about 0.3 s later while a Steam Controller or puck is plugged in.
- **Menu:** the fork's Ctrl+Alt+Shift+O can't work, because Tsuki keeps every Ctrl+Alt+Shift combination from plugins. The first three of the four buttons still reach the game before the fourth is pressed.
- **Menu:** Tsuki has no way for a plugin to end the game on the PC, or to change bitrate, codec, scaling or pacing during a stream. Windows with Tsuki's D3D11 renderer only.
- **Menu:** full screen, minimize and mouse mode need the stream window to have focus. Disconnect works without it.

## Tests

`stick-merge` and `steam-controller` are the fork's tests, unchanged. `players` checks who is which player. `controllers` runs the finished plugin with SDL's virtual controllers and a made-up Steam Controller. `menu` opens and uses the menu with virtual controllers, keys and a mouse, and checks that nothing reaches the game. It saves pictures to `build/pictures`.

**Not tested:** a real Steam Controller, a real DualSense's touchpad and gyro, and a stream. The plugin did find and open the wireless puck on the PC it was made on, but no controller was turned on.

`fork/` is from [moonlight-qt-cui](https://github.com/xanderfrangos/moonlight-qt-cui) at `3d9f1f65`, unchanged, with `Limelight.h` from the moonlight-common-c it uses.
