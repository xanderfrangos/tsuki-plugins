# Timestamp Pacing

Shows each frame at the time the host captured it, smoothed the way the `moonlight-qt-cui` fork does it. Tsuki's stats and graphs keep working.

In Tsuki's demo clip on a 240 Hz screen with V-Sync, frames off the source's rhythm by more than 2 ms went from 19.4% to 1.9%.

## Settings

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

- It helps most with VRR, where it adds about 5 ms of delay. At a fixed refresh rate the gain varies, and there is none when the frame rate is close to it.
- It can't skip a late frame to catch up, because Tsuki shows every frame it is given.
- It hasn't been tried in Steam's Game Mode on a real device.

## In the code

- `plugin.cpp` runs in front of Tsuki's `core.vrr` and only replaces the time each frame is shown. `linux.cpp` does the same on Linux, where it also reads the screen's refreshes and Steam's settings from Gamescope.
- `pacer.h` picks the time, with the fork's rules in [fork](fork/README.md).
- `ctest --test-dir build -R timestamp` tests the rules. On Linux it also runs the plugin in Tsuki's plugin loader.
- `test\demo.ps1` plays the demo clip with and without the plugin, in the copy of Tsuki that `test.ps1` makes. `test\compare.py` then compares the two.
