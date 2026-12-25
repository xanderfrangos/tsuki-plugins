# Porting this fork's features to Tsuki

Based on [Tsuki](https://github.com/Nonary/Tsuki) at `96b5b3e` and the [Streaming SDK](https://github.com/Nonary/Streaming-SDK) at `62170b4`, both from 2026-12-22. Most of this comes from reading the source and docs. The features marked "Built" below now exist as Windows plugins in [`plugins`](../plugins), and this page was corrected on 2026-12-24 with what building them showed. None has been used in a live stream yet. Tsuki was first published on 2026-12-21, so plugin rules may still change.

The features themselves are described in [fork-features.md](fork-features.md).

## What kinds of plugin exist

| Kind | What it can hold | Who installs it |
| --- | --- | --- |
| Repository plugin | Data only: a brightness curve, or a face button swap on Windows | Any user, from inside Tsuki |
| Core plugin | Native code or a full launcher UI, placed in the `core-plugins` folder | Whoever puts the files there |
| Module update | A signed replacement for a built-in part, such as input or rendering | Whoever controls the signing key |

**Every port below is a core plugin or a module.** None of these features fit in a repository plugin, so users could not install them from Tsuki's plugin page today.

Plugin settings can be on/off, a list of choices, or a whole number. Tsuki draws the settings page. Changes apply to the next stream, and they are shared by all PCs and apps.

## Summary

Tsuki has two separate display paths on Linux, so they get a column each:
- **Linux 8-bit:** SDR H.264, HEVC or AV1, shown through OpenGL.
- **Linux PyroWave:** every PyroWave stream, which includes all HDR, 10-bit and 4:4:4, shown through Vulkan.

"Built" means there is a plugin that loads in Tsuki and passes tests without a game PC. Everything else is what the code suggests.

| Fork feature | Plugin type | Windows | Linux 8-bit | Linux PyroWave |
| --- | --- | --- | --- | --- |
| Timestamp Pacing | `video-pacing`, on Linux `video-repair` | Built | Built, for X11 and Game Mode | Built, for X11 and Game Mode |
| Audio buffer, fades, output choice | `audio-output` | Built | Built | Built |
| Steam Controller 2026 | `controller-source` | Built, not tried with a real one | Yes | Yes |
| Multiple controllers, order, disable, stick merge | `controller-source` | Built | Built | Built |
| FSR1, MAKO, Lanczos | `video-filter` + `video-draw` | Built | Likely, needs OpenGL versions | No |
| LS1 | `video-filter` + `video-draw` | Built | Hard, its shaders must be translated first | No |
| Bicubic, Mitchell | `video-filter` + `video-draw` | Built | Likely, needs OpenGL versions | No |
| Debanding, dithering, blue noise grain | `video-filter` + `video-draw` | Built | Likely, needs OpenGL versions | No |
| Performance graphs and stream info | `video-draw` + `session-hooks` + `client-protocol` | Built | Ready, once Tsuki lets plugins draw there | The same |
| In-stream Moonlight menu | `video-draw` + `desktop-input` | Built | Ready, once Tsuki lets plugins draw there | The same |
| Gamepad UI | `launcher-ui` | Built | Built | Built |
| Per-app stream settings | `launcher-ui` | Built | Built | Built |
| Intra Refresh | None suitable | No | No | No |
| Live setting changes, command-line options | None suitable | No | No | No |

On Linux 8-bit, the `video-repair` plugin type takes the place of `video-draw`.

## Good candidates

### Timestamp Pacing
- The timing logic is already in one self-contained file, `timestamppacingpolicy.h`. It only needs the options header beside it.
- Tsuki gives a pacing plugin the frame number, stream timestamp, arrival and decode times, and display feedback. The plugin answers with a time to show each frame. It works at a fixed refresh rate as well as with VRR.
- Smoothing, target, buffer limits and buffer rule all fit as plugin settings.
- Limits:
  - It can run alongside Tsuki's pacing plugin by declaring that it supports `core.vrr`. Then it only picks the frame times, and Tsuki's stats and graphs keep working.
  - With V-Sync off, Tsuki only asks a pacing plugin when VRR is on. With VRR off, frames are shown as soon as they are ready.
  - Holding a frame also delays decoding the next one, because Tsuki does both on one thread. The plugin has to subtract that wait.
  - On Linux, Tsuki only starts pacing on Wayland, and Steam's Game Mode uses X11. The `video-repair` type for FSR Frame Smoothing is asked for a time in every mode, so the Linux version takes that part's place.
  - Tsuki owns the window and V-Sync, so the late-frame V-Sync changes cannot move with it. Reading Gamescope's state and the screen's refreshes can, and does.
  - Under X11 nobody tells a plugin when a frame was really shown, so the fork's late-frame correction on Gamescope can't move either.
  - Repeated frames can be detected. `modeled_lead_us` is zero when the host reports no latency, which is all the check needs.

### Audio buffer, fades and output choice
- Tsuki's audio starts at 20 ms queued and refuses new audio above 60 ms. It has no fades or adjustable buffer.
- A plugin receives decoded sound and owns playback, so it can hold the buffer, fade in and out, crossfade when catching up, and choose the output backend.
- Tsuki already fills in missing audio packets before the plugin sees them. For packets that are only late, the fork has the decoder stretch the sound. A plugin can't do that, so it fades out and back in.
- Our code decodes and plays in the same place. The decoding half has to be removed.

### Steam Controller 2026
- The extended controller plugin supports the raw reports, touch, motion, battery and haptics it needs. Tsuki lists direct Steam Controller support as unfinished.
- The core, link and protocol files do not depend on Qt or SDL. Only the host layer needs rewriting.
- The plugin replaces Tsuki's controller input, so it must also handle ordinary controllers. Touchpad, gyro and trigger rumble work through a plugin. DualSense adaptive triggers, light bar, speaker and detailed haptics don't, because Tsuki sends those straight to the built-in input. Nonary may prefer it as part of that module.
- This code came from jlobue10 through Nonary's fork, so check whether that port is already planned.

### Controller order, disable and stick merge
- Tsuki's built-in input only sends one controller. A plugin can send up to 16.
- Extra controllers get buttons, sticks, triggers and battery. Tsuki only passes rumble, touch and gyro for the first one.
- That makes multiple controllers the larger gain, with order, disable and stick merge added on top.
- This should be the same plugin as the Steam Controller, because only one can run.
- The settings types cannot show a live controller list. Reordering and Identify need a custom launcher page.

### Performance graphs and stream info
- One plugin can collect the numbers and another can draw them over the picture.
- Network, decode, submission, display, audio clock and packet loss data are available. The detailed samples only arrive if a small `client-protocol` file asks for them. Graphs of our pacing buffer use numbers shared by the Timestamp Pacing plugin.
- Tsuki already has a stats display, a frametime graph and capture latency. Port only the graphs it lacks.
- Adding a data-collecting plugin also switches Tsuki to a different network path, which needs testing.

### Scaling, debanding, grain and dithering
One plugin can do all of this on Windows with the current SDK. It uses two plugin types in the same library:
1. The `video-filter` half sees each decoded frame first, at the stream's size and bit depth. It keeps a copy and changes nothing.
2. The `video-draw` half has control of the whole finished picture. It ignores the version Tsuki already scaled and draws the kept frame with our shaders.

Tsuki still controls pacing, VRR, the stats display and showing the frame.

The plugin ran through Tsuki's unmodified Windows presenter with 10-bit and 8-bit streams:

| Upscaling error against a true 1080p picture, lower is better | From 360p | From 720p |
| --- | --- | --- |
| Tsuki alone | 14.7 | 7.9 |
| MAKO | 12.7 | 5.9 |
| FSR1 | 10.2 | 3.8 |
| LS1 | 8.7 | 3.1 |

The test picture is made of rings and thin slanted lines, so this shows that the scalers work, not which looks best on a game. An earlier version of this table came from the proof, which only measured every third pixel. At 720p those are the easiest ones.

| Other tests | Tsuki alone | With our shaders |
| --- | --- | --- |
| Lanczos, fine stripes from 720p to 506p, leftover flicker pattern | 0.231 | 0.002 to 0.003 |
| Debanding and dithering, longest flat band | 48 pixels | 7 to 11 pixels |
| Blue noise grain, longest flat band, light / medium / strong | 48 pixels | 11 to 12 / 3 / 2 pixels |

Grain kept the average brightness and left pure black and pure white untouched. LS1 loaded its shaders from the installed Lossless Scaling, and all five sharpness settings worked.

| GPU time per frame on this PC, across several runs | |
| --- | --- |
| MAKO, 1440p to 4K | 0.4 to 1.0 ms |
| FSR1, 1440p to 4K | 0.5 to 1.0 ms |
| LS1, 1440p to 4K | 0.6 to 1.2 ms |
| Blue noise grain, 4K | 0.7 to 1.7 ms |
| Lanczos, 4K to 1440p | 0.8 to 1.8 ms |
| Debanding and dithering, 4K | 1.5 to 2.6 ms |

**CPU time is the bigger cost.** Each frame has to be copied to the graphics card. The proof copied it twice. The plugin copies once, straight into upload memory, and takes less than half the time in the same test: 0.65 ms instead of 1.5 ms for a 1440p stream, and 1.4 ms instead of 4.1 ms for 4K.

- Not tested: a live stream, a real HDR screen, and anything on Linux. HDR was only tested by telling the display code it had an HDR screen. LS1 is SDR only.
- Limits on Windows:
  - FSR Frame Smoothing would have to be off, because the plugin draws over the smoothed picture.
  - HDR streams on an SDR display would need tone mapping in the plugin. For now it leaves those to Tsuki.
  - PyroWave loses a shortcut that decodes straight into GPU memory.
  - Only one filter and one picture effect can run, so all of these belong in one plugin.
- Linux 8-bit:
  - Drawing plugins do not run there, but the `video-repair` plugin type gets the OpenGL renderer. It can draw the final picture from the frame kept by the filter half, and Tsuki keeps pacing on Wayland.
  - It takes the place of FSR Frame Smoothing.
  - The shaders need OpenGL versions.
- Linux PyroWave:
  - This path refuses filter and renderer plugins, and gives repair plugins no GPU access. It needs a modified `client.render` module, which is a custom build of that part of Tsuki.

## Possible with real compromises

### In-stream menu
- Drawing the menu and using it with a mouse and keyboard fits on Windows.
- **Controller buttons go to the game while an ordinary menu plugin is open.** Ours is built into the controller plugin, which holds them back.
- Tsuki keeps every Ctrl+Alt+Shift shortcut from plugins, so the fork's Ctrl+Alt+Shift+O can't work. Ours uses Ctrl+Alt+O.
- A menu can toggle stats, fullscreen, minimize, mouse mode and disconnect. It cannot end the game on the PC, or change Tsuki's bitrate, codec, scaling or pacing during a stream.

### Gamepad UI and per-app settings
- Tsuki allows a complete replacement launcher, and only one can be active.
- The look, layout and artwork ideas can move over. The QML itself refers to our settings, system and PC classes hundreds of times, so this is a rewrite.
- A replacement launcher must also provide pairing, settings and error screens. Tsuki's plugin settings window can be opened from any launcher.
- Tsuki's settings logic can be packed into another launcher when it is built, so both start streams with the same options.
- Native code can't be included, so the fork's banding-free gradients and controller status don't carry over. Holding a direction doesn't repeat, because Tsuki only reports button presses.
- Per-app settings fit here, since the launcher chooses the options for each stream. Tsuki's saved video settings are per PC.

## Needs a change in Tsuki or the SDK first

- **Anything drawn on the picture on Linux.** This covers scaling, effects, graphs and the menu. Ours are [prepared](../linux/README.md#what-is-prepared) for a `video-draw` type there. PyroWave streams use Vulkan and the others OpenGL, so it may lend two different things.
- **Intra Refresh.** Tsuki always tells the host it is off. Plugins may only send settings under a different name prefix. This is a small change in Tsuki itself.
- **Force Vulkan and command-line options.** These belong to the app, not a plugin.

## Already in Tsuki

No port is needed for:
- VRR Pacing Mode, Ultra Low Latency and capture-to-display latency
- PyroWave and calibration
- DualSense haptics
- PC sleep and wake
- Per-PC settings
- The Steam Deck GPU power hold (Deck only, while ours covers more AMD GPUs)

## What's left

1. **Try the plugins in live streams.** That is the one thing the tests can't do. HDR screens, long sessions, and a real Steam Controller and DualSense matter most.
2. **The scaler on Linux,** once Tsuki lets plugins draw there.
3. **Try Timestamp Pacing and the Audio Buffer on SteamOS,** in a stream in Game Mode, with VRR and without.
4. **Ask Nonary** about Intra Refresh, drawing plugins on Linux, ending the game from a menu, and passing DualSense features to controller plugins.

## Before sharing

- **Licensing.** This fork is GPLv3, and so are parts of Tsuki. Tsuki's own docs say project licensing is still open. Settle this with Nonary before sharing ported builds.
- **Trust.** Core plugins run with the same access as the app, so users should only install builds they trust.
