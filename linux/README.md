# Gamepad UI on Linux and SteamOS

Adds the [Gamepad UI](../plugins/gamepad-ui/README.md) to Tsuki's AppImage without changing the AppImage. Tsuki can replace some of its parts with files from a user folder, if they are signed with a key it was told about. This uses that.

## Install

Copy `build/linux/tsuki-plugins` to the Linux PC and run this in that folder:

```bash
bash install.sh ~/Applications/Tsuki.AppImage
```

It prints the launch options to set for Tsuki in Steam. Without them, Tsuki starts with its normal launcher.

- **Update:** run it again with a newer package.
- **Remove:** `bash install.sh --remove`, then clear the launch options.
- **After a Tsuki update:** nothing to do. If the Gamepad UI no longer starts, clear the launch options and build a new package.

Everything is in `~/.local/share/tsuki-plugins`. Settings per game and the controller order are in `~/.local/share/moonlight-7/xanderfrangos`.

## What is in it

- **The launcher**, with the same pages as on Windows. Settings that Tsuki doesn't have on Linux are left out.
- **The blur, controller reading and saved files**, as a native library.
- **Controller input for streams**, so they follow the Controllers page: several players, their order, and controllers that are turned off.

Our controller input takes the place of Tsuki's. DualSense adaptive triggers, light bar, speaker and detailed haptics only work with Tsuki's. To keep that one, add `--without-controllers`, which also hides the Controllers page. The Steam Controller (2026) is left to Steam.

The other plugins aren't available here. Tsuki only lets plugins draw over the stream on Windows, and the rest is written for Windows.

## Build

`new-signing-key.ps1` makes the signing key once, in `.tsuki-plugins` in your Windows user folder. Keep it, and never commit it. Only its public half is in the package.

`package-linux.ps1` builds in WSL, on the distribution the AppImage was built on (Debian 13), since the native library needs the same Qt. Run it again when the AppImage gets a newer Qt.

## Checks

`package-linux.ps1` runs these each time:
- The controller, launcher and helper tests from Windows, on Linux
- The finished package with the real AppImage, in an empty home folder: installing, starting, updating, a damaged file, and removing

On a real device with SteamOS 3.10.3: installing, starting without a window, loading the controller input, and finding the controller that Steam provides. SDL only shows that one to programs started from Steam.

**Not tested:** a stream, pressing buttons, and drawing with a real graphics card on Linux.
