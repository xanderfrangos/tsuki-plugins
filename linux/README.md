# Linux and SteamOS

Adds the [Gamepad UI](../plugins/gamepad-ui/README.md), [Timestamp Pacing](../plugins/timestamp-pacing/README.md) and the [Audio Buffer](../plugins/audio-buffer/README.md) to Tsuki's AppImage without changing the AppImage. Tsuki can replace some of its parts with files from a user folder, if they are signed with a key it was told about. This uses that.

## Install

Copy `build/linux/tsuki-plugins` to the Linux PC and run this in that folder:

```bash
bash install.sh ~/Applications/Tsuki.AppImage
```

It prints the launch options to set for Tsuki in Steam. Without them, Tsuki starts with its normal launcher.

- **Needs a recent Tsuki.** It was tested with `81bab9d`. The script stops if the AppImage is too old.
- **Update:** run it again with a newer package. If you had Timestamp Pacing on in a package from before 27 December 2026, turn off *FSR Frame Smoothing* afterwards. The two used to share a switch, so it would come on.
- **Remove:** `bash install.sh --remove`, then clear the launch options.
- **After a Tsuki update:** nothing to do. If the Gamepad UI no longer starts, clear the launch options and build a new package.

Everything is in `~/.local/share/tsuki-plugins`. Settings per game, the controller order and the settings of the two plugins are in `~/.local/share/moonlight-7/xanderfrangos`.

## What is in it

- **The launcher**, with the same pages as on Windows. Settings that Tsuki doesn't have on Linux are left out.
- **The blur, controller reading and saved files**, as a native library.
- **Controller input for streams**, so they follow the Controllers page: several players, their order, and controllers that are turned off.
- **Timestamp Pacing**, off until you turn it on in the Gamepad UI under *Settings > Timestamp pacing*.
- **The Audio Buffer**, always on. Its settings are under *Settings > Audio*.

Three of these take the place of a part of Tsuki, which has a cost:

| Part | What you lose | Leave it out with |
| --- | --- | --- |
| Controller input | DualSense adaptive triggers, light bar, speaker and detailed haptics | `--without-controllers`, which also hides the Controllers page |
| Timestamp Pacing | Tsuki's timing for VRR and frame pacing while it is on. Turned off, Tsuki's works as before | `--without-pacing` |
| Audio Buffer | Nothing known | `--without-audio` |

The Steam Controller (2026) is left to Steam.

## What is prepared

Tsuki only lets plugins draw over the stream on Windows. The graphs, the in-stream menu and the scaler are ready for the day it does on Linux, but they aren't in the package:

- **Graphs and in-stream menu:** complete. They build, look the same as on Windows, and pass the same tests with a made-up Tsuki.
- **Scaler:** its math is shared with Windows, and its shaders compile for Vulkan. The part that runs them is missing, because it depends on what Tsuki will lend.
- **LS1:** its shaders are in Windows' format, so they would have to be translated on the device first.

What Tsuki will lend is a guess, based on what its frame smoothing plugins get on Linux. It is all in [`common/draw_linux.h`](../common/draw_linux.h) and `common/overlay_linux.cpp`. Only the tests use it. The normal build refuses to draw, so a wrong guess can't crash a stream. When Tsuki has the real thing:

1. Change those two files to match.
2. Write the scaler's renderer around `plugins/scaler/recipe.h` and the compiled shaders.
3. Use the `menu` library instead of `controllers` in `package-linux.ps1`, and add `graphs`.

If PyroWave streams lend something else than the rest, they need a second version of step 1.

## Build

`new-signing-key.ps1` makes the signing key once, in `.tsuki-plugins` in your Windows user folder. Keep it, and never commit it. Only its public half is in the package.

`package-linux.ps1` builds in WSL, on the distribution the AppImage was built on (Debian 13), since the native library needs the same Qt. Run it again when the AppImage gets a newer Qt.

Besides Tsuki's packages for the AppImage, it needs `libsdl2-dev`, `libfreetype-dev`, `glslang-tools` and `spirv-tools`.

## Checks

`package-linux.ps1` runs these each time:
- The controller, launcher, helper, graphs, menu and sound tests from Windows, on Linux
- Timestamp Pacing with a made-up Gamescope and screen, at the common frame rates
- The finished package with the real AppImage, in an empty home folder: installing, starting, updating, a damaged file, and removing. It also plays Tsuki's test clip with and without Timestamp Pacing, and test sound through the Audio Buffer, without a screen or speakers

On a real device with SteamOS 3.10.3: installing, starting without a window, loading the controller input, and finding the controller that Steam provides. SDL only shows that one to programs started from Steam. Timestamp Pacing and the Audio Buffer load there too. Timestamp Pacing reads the screen's refreshes and Steam's frame limit from Game Mode while Tsuki's test clip plays out of sight.

**Not tested:** a stream, pressing buttons, drawing with a real graphics card on Linux, sound on real speakers, and how Timestamp Pacing looks on a real screen.
