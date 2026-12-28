# Timestamp Pacing

Shows each frame at the time the host captured it, smoothed the way the `moonlight-qt-cui` fork does it. Tsuki's stats and graphs keep working.

In Tsuki's demo clip on a 240 Hz screen with V-Sync, frames off the source's rhythm by more than 2 ms went from 19.4% to 1.9%.

## Settings

Tsuki only runs one pacing plugin. Pick this one under Settings → Plugins → Core, where Tsuki asks which to use. On Windows, `install.ps1` does that. Turn off Tsuki's sandbox for core plugins first, see the [main README](../../README.md#tsukis-sandbox). With the sandbox on and this plugin picked, Tsuki has no frame pacing.

| Setting | Default | |
|---|---|---|
| Use Timestamp Pacing | On | |
| Smoothing | Light | Standard is steadier at a locked frame rate, but slower to follow a changing one. Off uses the host's times as they are |

It needs Frame Pacing on and Ultra Low Latency off, and then works in these modes:

| V-Sync | VRR | On Windows | On Linux |
|---|---|---|---|
| On | Off | This plugin | This plugin |
| Off | On | This plugin | This plugin |
| On | On | Tsuki's pacing | This plugin |
| Off | Off | No pacing | No pacing |

On Linux with VRR, Frame Pacing and Ultra Low Latency don't matter. In Wayland windows, Tsuki's pacing is always used.

## Known gaps

- While it is picked, the settings page of Tsuki's pacing isn't used. That one only has the thickness of the lines in Tsuki's timing graph, which stays at 2 pixels.
- It helps most with VRR, where it adds about 5 ms of delay. At a fixed refresh rate the gain varies, and there is none when the frame rate is close to it.
- It can't skip a late frame to catch up, because Tsuki shows every frame it is given.
- It hasn't been tried in Steam's Game Mode on a real device.

## Files

| File or folder | What it does |
|---|---|
| `plugin.cpp` | The plugin on Windows. It passes everything on to Tsuki's `core.vrr` and only replaces the time each frame is shown |
| `core_vrr.h` | Loads Tsuki's `core.vrr` from its folder, for both |
| `linux.cpp`, `display_linux.h` | The same on Linux, and what it reads about the screen and Steam's settings there |
| `pacer.h` | Picks the time for each frame, for both |
| `settings.h` | Turns the plugin's settings into the fork's |
| `video-pacing.*.json` | Tells Tsuki about the plugin and its settings. `linux` has the one for Linux |
| `fork` | The fork's timing rules, see [its README](fork/README.md) |
| `CMakeLists.txt` | Builds the plugin and the tests |
| `test` | The tests, stand-ins for Tsuki's pacing and the screen, and a demo |

## Build and install by hand

Set up the tools and get the source as the [main README](../../README.md#build) says. Then build only this plugin, in the repository's folder:

```bash
cmake -S . -B build
cmake --build build --target core.vrr.xanderfrangos.timestamp
```

`build/out/timestamp-pacing/core-plugins` then has the library, `core.vrr.xanderfrangos.timestamp.dll` or `.so`, and its JSON file. Close Tsuki and copy them into the `core-plugins` folder next to `tsuki`:

```powershell
Copy-Item build\out\timestamp-pacing\* C:\Tsuki -Recurse -Force     # Windows
```
```bash
cp -R build/out/timestamp-pacing/. ~/Tsuki/                       # Linux
```

To remove it, delete the same files from `core-plugins`. Tsuki then uses its pacing again.

## Test

- `ctest --test-dir build -R timestamp` tests the rules, and runs the plugin in Tsuki's plugin loader.
- `test\demo.ps1` plays the demo clip with and without the plugin, in the copy of Tsuki that `test.ps1` makes. `test\compare.py` then compares the two.
