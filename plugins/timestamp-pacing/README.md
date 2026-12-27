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

## Linux and SteamOS

On Linux it takes the place of Tsuki's pacing (`core.vrr`) and runs that behind it, like on Windows. It is made for X11, which Steam's Game Mode uses for games, but hasn't been tried on a real device yet. Turn it on in the Gamepad UI. See [linux/README.md](../../linux/README.md) for installing.

Tsuki only asks for a time with VRR, or with V-Sync and frame pacing. The Gamepad UI turns on frame pacing for you. With VRR and V-Sync both off, or with Ultra Low Latency and no VRR, this does nothing. FSR Frame Smoothing can be on at the same time.

It follows Steam's performance settings during the stream, as the fork does:

| Steam's setting | Frames are shown |
|---|---|
| VRR | At their own times |
| Frame limit, or nothing special | On the screen's refreshes, which it reads from the graphics driver |
| Allow Tearing | At their own times |

Under Wayland it does nothing, because Tsuki's own pacing runs there.

Simulated on Gamescope, with made-up network and drawing times. "Uneven" is as above, next to Tsuki without VRR, frame pacing and frame smoothing.

| | Uneven, Tsuki | Uneven, plugin | Delay, Tsuki | Delay, plugin |
|---|---|---|---|---|
| 90 FPS, VRR | 41.9% | 0.7% | 2.5 ms | 8.7 ms |
| 90 FPS, Allow Tearing | 43.9% | 0.7% | 2.4 ms | 8.7 ms |
| 30 FPS on 90 Hz | 73.4% | 0.2% | 10.4 ms | 15.6 ms |
| 60 FPS on 120 Hz | 15.2% | 10.2% | 8.0 ms | 10.8 ms |
| 90 FPS on 90 Hz | 0.1% | 0.1% | 26.0 ms | 26.0 ms |
| Steam Deck recording, 60 FPS, 120 Hz with VRR | 18.2% | 1.0% | 2.4 ms | 7.9 ms |
| Steam Deck recording, 60 FPS, 120 Hz | 12.0% | 9.8% | 9.0 ms | 11.3 ms |

**Use VRR if the screen has it.** That is where this helps most. At a fixed refresh rate close to the frame rate, frames queue up in Gamescope with or without it. Streaming a few FPS below the refresh rate avoids that.

What the fork does on Gamescope and this can't: move the picture by one refresh when frames keep arriving just too late, and learn from when each frame was really shown. Tsuki doesn't tell a plugin that under X11.

## Known gaps

- Tsuki shows every frame it is given, one per refresh. The plugin can't skip a frame to catch up, as the fork can.
- Tsuki doesn't pass on the host's latency for each frame, only whether there was one. That is enough to spot repeated frames.
- The buffer can start high after a slow first second, then shrinks.

## Test it

- `ctest --test-dir build\cmake` runs the fork's tests of the timing rules.
- `test\demo.ps1` plays the built-in clip in the test copy with and without the plugin, then `python test\compare.py` prints the table above.
- `test\replay.ps1` feeds two recorded sessions through both plugins.
- On Linux, `timestamp-linux-test` makes the table above, and `timestamp-linux-test <FPS> <recording.csv>` scores a recording. `display-probe` only prints what it can read about the screen on a device.

`fork/` holds the fork's timing rules, unchanged. See [fork/README.md](fork/README.md).
