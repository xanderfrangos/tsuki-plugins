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

## Graphs, in-stream menu and scaler

These add something to Tsuki instead of taking the place of a part, and Tsuki only takes additions from inside its package. `appimage.sh` puts them into a copy of the AppImage:

```bash
bash linux/appimage.sh Tsuki-1.0.0-x86_64.AppImage <build folder> Tsuki-1.0.0-graphs-menu-scaler-test-x86_64.AppImage
```

The build folder is the one `package-linux.ps1` uses in WSL. The result works with the same launch options, and needs making again for a new Tsuki or new plugins. Our controller input is in it too, because the menu shares a library with it. There it has a settings page, as on Windows.

- **Show them:** Select+L1+R1+X for the graphs, Start+Select+L1+R1 for the menu.
- **Both of Tsuki's displays work:** OpenGL for 8-bit streams, and Vulkan for PyroWave, 10-bit and 4:4:4. The graphs and the menu have both in `common/overlay_linux.cpp`, and the scaler in `plugins/scaler/opengl.cpp` and `vulkan.cpp`.
- **LS1 needs Lossless Scaling from Steam,** as on Windows, and works with SDR streams only. Its shaders are read from there when a stream starts, and translated in memory by `vkd3d-shader` from Steam's Linux runtime, which comes with Proton. Nothing is copied. This follows the fork, which only does it for Vulkan. If either is missing, Tsuki scales instead.
- **The scaler needs a copy of each frame,** even when there is nothing to scale. PyroWave can't decode straight into GPU memory then. Turn both of its halves off when you don't use it. Tsuki also copies the picture for it. WSL's software graphics are too slow for that, so with the scaler in the AppImage, `test-package.sh` fails there on the 4K clip with Timestamp Pacing and FSR Frame Smoothing. A Steam Deck shows the clip in full.

Time per frame on a Steam Deck, with a 10-bit 4:2:0 stream:

| | CPU | GPU |
|---|---|---|
| FSR1, 540p to 800p | 0.2 ms | 1.4 ms |
| FSR1, 1080p to 1440p | 0.8 ms | 4.3 ms |
| FSR1, 1440p to 4K | 1.3 ms | 9.5 ms |
| MAKO, 1440p to 4K | 1.2 ms | 5.8 ms |
| LS1, 540p to 800p | 0.2 ms | 2.2 ms |
| LS1, 1080p to 1440p | 0.8 ms | 7.9 ms |
| LS1, 1440p to 4K | 1.2 ms | 14.1 ms |
| Lanczos, 1080p to 720p | 0.8 ms | 2.3 ms |

## Build

`new-signing-key.ps1` makes the signing key once, in `.tsuki-plugins` in your Windows user folder. Keep it, and never commit it. Only its public half is in the package.

`package-linux.ps1` builds in WSL, on the distribution the AppImage was built on (Debian 13), since the native library needs the same Qt. Run it again when the AppImage gets a newer Qt.

Besides Tsuki's packages for the AppImage, it needs `libsdl2-dev`, `libfreetype-dev`, `libvulkan-dev`, `libegl-dev`, `glslang-tools`, `spirv-tools` and `spirv-cross`. In WSL, the `spirv-cross` from MSYS2 is used if there is no other. The tests that end in `-vulkan` also need a Vulkan driver, such as `mesa-vulkan-drivers`, and `vulkan-validationlayers`. Without them, those tests are skipped.

## Checks

`package-linux.ps1` runs these each time:
- The controller, launcher, helper, graphs, menu and sound tests from Windows, on Linux
- Timestamp Pacing with a made-up Gamescope and screen, at the common frame rates
- The finished package with the real AppImage, in an empty home folder: installing, starting, updating, a damaged file, and removing. It also plays Tsuki's test clip with and without Timestamp Pacing, and test sound through the Audio Buffer without speakers. The clip with it opens a window for 10 seconds

On a real device with SteamOS 3.10.3: installing, starting without a window, loading the controller input, and finding the controller that Steam provides. SDL only shows that one to programs started from Steam. The Audio Buffer loads there too. An older version of Timestamp Pacing read the screen's refreshes and Steam's frame limit from Game Mode while Tsuki's test clip played out of sight.

On a Steam Deck, the graphs, the menu, FSR1 and LS1 were also drawn over Tsuki's test clip (OpenGL) and a 10-bit clip (Vulkan), with the pictures checked by eye. `scaler-pictures-test` ran there too: with every setting, its pictures were within one step of the ones from Windows, three of 1023 for FSR1 in HDR, or eight of 1023 for LS1, in at most 0.005% of its values. The tests only cover LS1 where Lossless Scaling is installed. `MOONLIGHT_LOSSLESS_SCALING_DLL` and `MOONLIGHT_VKD3D_SHADER_PATH` say where both are, if they aren't in Steam's folders.

**Not tested:** a stream, pressing buttons, PyroWave and HDR streams with the graphs, the menu or the scaler, sound on real speakers, and how Timestamp Pacing looks on a real screen.
