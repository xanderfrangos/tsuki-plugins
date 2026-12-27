# Controllers and In-Stream Menu

Several controllers at once in Tsuki, in an order you choose, and a menu over the stream. They share one library, because only the controller half can keep button presses from the game while the menu is open.

## Controllers

`core.controller-source.xanderfrangos.pads`

- **Up to 16 controllers**, each as a separate player. Tsuki alone sends one.
- **Controllers page:** in our [Gamepad UI](../gamepad-ui/README.md). It lists the controllers, sets their order, turns single ones off and has Identify. Streams follow it, whichever launcher they start from.
- **New controllers** join after the ones on that page, PlayStation and Nintendo first. A player keeps the same place when a controller is unplugged and comes back.
- Rumble, trigger rumble, touchpad, gyro, battery and paddles, as Tsuki has without the plugin. The Guide button isn't sent, also as in Tsuki, but the menu can press it.

**On Linux** only this half is used, without settings, as part of the [package for SteamOS](../../linux/README.md). The menu needs [an AppImage with it in it](../../linux/README.md#graphs-in-stream-menu-and-scaler).

## In-Stream Menu

`core.video-draw.xanderfrangos.moonlight-menu` and `core.desktop-input.xanderfrangos.moonlight-menu`

Opens with a controller shortcut or **Ctrl+Alt+Shift+O**, and works with controllers, keyboard, mouse and touch. The game gets nothing while it is open. A button still held when it closes stays hidden until it is let go.

| Page | Has |
| --- | --- |
| Main | Disconnect, End Session, gamepad mouse mode, Press Guide Button |
| Advanced | Toggle Stream Statistics, Change Settings, full screen, minimize, desktop mouse mode |
| Change Settings | At the side, so the picture stays visible. Each setting has a list of choices |

**Change Settings** only shows what applies to the stream and what is installed:
- With *Upscalers and Picture Effects*: FSR1, LS1 and MAKO with sharpness, dithering and banding
- With *Timestamp Pacing*: Timestamp pacing
- Started from our Gamepad UI: bitrate, V-Sync and VRR, which reconnect the stream

Changes apply at once and are saved in Tsuki's plugin settings.

**Settings**
- **Controller shortcut:** Start+Select+L1+R1, Start+Select, Hold Select or Hold Start, with the fork's timing. A button that might open the menu reaches the game a moment later. Start+Select+L1+R1 always works too.

It has the fork's Gamepad UI style if Tsuki starts with our Gamepad UI, and the fork's desktop style otherwise.

**Gamepad mouse mode** needs Tsuki's setting for it. It is turned on from the menu or by holding Start, and works at the fork's speed.

With the menu turned off, Start+Select+L1+R1 disconnects, as in Tsuki.

## Known gaps

- It takes the place of Tsuki's controller input. **DualSense adaptive triggers, light bar, speaker and detailed haptics don't work** while it is on, because Tsuki sends those straight to its built-in input.
- Tsuki only passes rumble, touch and gyro for **player one**. Other players get buttons, sticks, triggers and battery.
- Tsuki tells the game PC what kind of controller player one is once per stream. Swapping to a different kind works, but the game keeps seeing the first one.
- Tsuki's plugin settings can't show a list of controllers, so the order can only be changed in the Gamepad UI.
- There is no driver for the Steam Controller (2026). It only works if Steam or SDL makes it an ordinary controller.
- **Menu:** when the four buttons are pressed one by one, the first three reach the game before the fourth. The fork does the same.
- **Menu:** audio settings can't change during a stream, because Tsuki plays sound in a separate program. Tsuki's text stats stay on top of the menu. Windows with Tsuki's D3D11 renderer only.
- **Menu:** gamepad mouse mode, stats, full screen and minimize need the stream window to have focus. Disconnect works without it.

## Tests

`players` checks who is which player. `controllers` runs the finished plugin with SDL's virtual controllers, and checks that it follows the Controllers page. `menu-pages` goes through every page, shortcut and setting with stand-ins for the other plugins and `moonlight-7.exe`. `menu-card` draws every page in both styles. `menu` runs the finished plugin with virtual controllers and keys, and checks that nothing reaches the game. Pictures go to `build/pictures`, and `tools/compare.py menu` compares them to the fork's.

**Not tested:** a real DualSense's touchpad and gyro, and a stream.
