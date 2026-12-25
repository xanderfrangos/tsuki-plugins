# Timestamp Pacing

Shows each frame at a smoothed version of the time the host captured it, like the `moonlight-qt-cui` fork does. Runs alongside Tsuki's pacing plugin (`core.vrr`), so stats, graphs and latency numbers keep working.

## When it does something

| V-Sync | Tsuki's VRR | Who times the frames |
|---|---|---|
| On | Off | This plugin |
| Off | On | Tsuki, or this plugin if you turn on "Also use it with VRR when V-Sync is off" |
| On | On | Tsuki |
| Off | Off | Nobody. Tsuki shows each frame as soon as it's ready |

Frame Pacing must be on and Ultra Low Latency off.

## Settings

| Setting | Default | |
|---|---|---|
| Smoothing | Light | Standard is steadier at a locked frame rate, but slower to follow a changing one |
| Frames ready on time | 990 of 1000 | Higher means fewer late frames but more delay |
| Smallest / largest buffer | 2 / 16 ms | |
| V-Sync margin | 2000 µs | How long before a refresh a frame goes to Windows. It adjusts itself |

## Results

Tsuki's built-in 60 FPS clip on a 240 Hz screen. "Uneven" is the share of frames shown more than 2 ms off the source's rhythm.

| Mode | Uneven, Tsuki | Uneven, plugin | Delay, Tsuki | Delay, plugin |
|---|---|---|---|---|
| V-Sync, fixed 240 Hz | 19.4% | 1.9% | 14.8 ms | 13.8 ms |
| V-Sync, G-Sync on in the driver | 1.3% | 0.0% | 4.5 ms | 11.3 ms |
| VRR, V-Sync off | 1.5% | 0.2% | 6.3 ms | 11.2 ms |

These are single 10-second runs. The delay is from decoding to the screen in the first row, and to Windows in the others.

Replays of two of the fork's recorded sessions give the same picture for VRR: 12.3% to 2.1% (Windows, 110 FPS) and 6.6% to 0.9% (Steam Deck, 60 FPS). At a fixed 120 or 144 Hz, it is about as even as Tsuki alone, because the frames don't line up with the refreshes either way.

## Known gaps

- Tsuki shows every frame it is given, one per refresh. The plugin can't skip a frame to catch up, as the fork can.
- Tsuki doesn't pass on the host's latency for each frame, only whether there was one. That is enough to spot repeated frames.
- The buffer can start high after a slow first second, then shrinks.
- No Gamescope handling and no Linux version.

## Test it

- `ctest --test-dir build\cmake` runs the fork's tests of the timing rules.
- `test\demo.ps1` plays the built-in clip in the test copy with and without the plugin, then `python test\compare.py` prints the table above.
- `test\replay.ps1` feeds two recorded sessions through both plugins.

`fork/` holds the fork's timing rules, unchanged. See [fork/README.md](fork/README.md).
