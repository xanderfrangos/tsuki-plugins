# What this fork adds to Moonlight

Compared on 2026-12-23: this fork's `master` (`3d9f1f65`) against
[moonlight-stream/moonlight-qt](https://github.com/moonlight-stream/moonlight-qt)
`master` (`552bc3b5`).

- **[N]** marks work that came from [Nonary's fork](https://github.com/Nonary/moonlight-qt).
  Everything else was added here. Many [N] features have since been adjusted here too.
- New features are off by default unless noted.
- This list comes from the source code. It doesn't claim every feature has been
  tested on every platform.

## 1. Gamepad UI

A second look for the app, made for gamepads and TVs. Turn it on with
**Use Gamepad UI** in Settings, or `--gamepad-ui` for one launch.

- **Layout**
  - Runs fullscreen, with larger controls and space at the edges for TVs that crop the picture
  - New fonts, icons, colors, rounded cards and dialog styling
  - No mouse hover effects
  - Streams always use borderless windowed mode
  - Turning it on suggests a 200% GUI scale on high-resolution displays
- **Top bar**
  - Page titles shown as a trail (such as PC > game list)
  - Clock
  - Connected controller count and battery
  - Shrinks to icons when there isn't enough room
- **PC list**
  - Larger cards with name, status in words and a colored dot
  - PCs that are off are dimmed
  - Friendlier empty screen that explains how to add a PC
- **Game list**
  - Larger box art with a glow and the full name on the focused game
  - The focused game's art is blurred behind the page
  - Marker for games that are already running
- **Bottom bar** with button hints that match the controller in use and the focused control
- **Starting and quitting a stream** shows the game's name over its blurred box art
- **Focus ring** that glides between controls

## 2. App changes in both desktop and Gamepad UI

- **GUI scale** setting, 100% to 400%, or `--gui-scale` for one launch
- **Controllers page** (new toolbar button)
  - Choose the order controllers are passed to the host
  - Turn individual controllers off
  - Identify a controller by rumble, or press a button to find its row
  - Shows battery level
- **Stream settings per PC and per app** (in each PC's and app's menu)
  - Covers resolution, frame rate, bitrate, HDR, V-Sync and pacing, codec, and YUV 4:4:4
  - An app follows its PC's settings, and a PC follows the global settings, until you change something
  - "Use global" and "Use PC setting" buttons undo a change
  - A badge marks PCs and apps with custom settings
- **Gamepad navigation**
  - Hold a direction to repeat, speeding up over time
  - Focus returns to where it was after closing a dialog or going back
  - Visible focus outline, sliders that work with a gamepad, and dialogs that keep focus
  - Controllers can reconnect while the app is open on Linux
- **Game list:** 2:3 box art, cropped from the center
- **Pairing:** PIN shown in large digits
- **Put PC to Sleep** tile in the game list, on hosts that support it **[N]**
- **Update check is turned off**, because other forks' releases don't match these builds

## 3. While streaming

### Moonlight menu

Opens over the stream, and works with a gamepad or keyboard.

- **Opening it**
  - Start+Select+L1+R1. **In upstream this disconnects right away; here it opens the menu.**
  - Ctrl+Alt+Shift+O on a keyboard
  - Optional extra shortcut: Start+Select, hold Select, or hold Start
- **Items:** Disconnect, End Session, gamepad mouse mode, Press Guide Button, Advanced
- **Advanced:** stream statistics and Change Settings
- **Change Settings** works without leaving the stream
  - V-Sync, VRR Pacing Mode, timestamp pacing, bitrate, downscaling filter, upscaling and sharpness, dithering, blue noise grain, and banding reduction
  - Only shows settings that affect the current stream
  - Bitrate changes, and starting or stopping VRR Pacing Mode, reconnect automatically

### Performance stats

- **Show text, graphs, or both** (both is the default arrangement)
- **26 graphs** in Network, Client and Audio groups, each can be turned on or off
  - Network: frame times, bandwidth, latency, jitter, drops, host smoothness
  - Client: decoding, rendering, queue depth, dropped frames, pacing, capture-to-display latency
  - Audio: buffer, gaps, device timing
- **Graph options:** size, height, position, history length and background opacity
- **Stream info labels:** resolution, FPS, pacing mode, codec, bit depth, HDR, chroma, renderer and upscaler
- **Frametime graph** with planned, submitted and displayed frames in separate lanes **[N]**
  - Toggle with Ctrl+Alt+Shift+F or Select+L1+R1+Y
- **Capture-to-display latency** and smoothness scores in the text stats, when the host supports them **[N]**

### Messages

- Shows warnings sent by the host **[N]**
- Warns when the VRR buffer reaches its limit; can be hidden **[N]**

## 4. Frame pacing

- **VRR Pacing Mode** (labeled **VRR** in Settings) **[N]**
  - Times each frame for a variable refresh rate display, with a small buffer that adapts to network and decoding delays
  - Needs V-Sync, and uses borderless fullscreen
  - Presets: Low Latency, Balanced (default) and Smooth, or custom values for buffer, target, history and tolerance
  - **Reduce judder** smooths small timing differences (on by default)
  - **Ultra Low Latency** uses scheduled presentation on supported Windows 11, SteamOS 3.10+, Linux Wayland, and external Mac displays
- **Timestamp pacing**
  - Shows frames at the times the host stamped them, with optional smoothing (Off, Light, Standard)
  - Works with V-Sync on or off, but not with VRR Pacing Mode
- **Steam Deck and Gamescope**
  - Follows Gamescope's refresh rate, VRR, Allow Tearing and frame limit
  - Hides the V-Sync controls Gamescope overrides
- **KDE Plasma:** keeps fullscreen streams on the faster direct path to the display **[N]**
- **High-performance GPU power** for AMD GPUs on Linux **[N]**
- **AMD low-latency decoding** on Linux, on by default **[N]**
- **Resolution and frame rate choices**
  - **Native** follows the current display's resolution or refresh rate
  - **Recommended** or **VRR** picks a rate slightly below the display's maximum (116 FPS at 120 Hz)

## 5. Picture quality

- **Upscaling**, for streams smaller than the window (Windows and Linux)
  - FSR1, with adjustable sharpness
  - MAKO Scaler, with adjustable sharpness
  - LS1, with adjustable sharpness. SDR only, and needs Lossless Scaling installed through Steam.
- **Downscaling**, for streams larger than the display: Bilinear (default), Bicubic, Mitchell or Lanczos
- **Dithering:** Fast, Balanced, High or Highest, with an option to change the pattern each frame
- **Blue noise grain:** Light, Medium or Strong
- **Reduce banding:** Grain Only, Light, Medium or Strong
- **Force Vulkan renderer** (Windows and Linux)

## 6. Video codec and network

- **PyroWave codec** for fast wired networks, with a compatible host **[N]**
  - Windows x64, Linux x64 and macOS
  - Falls back to H.264 when the host or GPU can't use it
  - Calibration tool that tests the connection and decoder, then suggests a bitrate. Works with a gamepad.
  - Packet speed setting
  - Finds network receive buffers that are too small and offers to fix them (Windows and Linux)
  - Warns about heavy packet loss or a bitrate the link can't carry
- **Intra Refresh** replaces large keyframes with a gradual refresh, which can help on Wi-Fi

## 7. Audio

- **Audio buffer** setting: Automatic (default) or 10 to 80 ms
- Fills short gaps and fades around longer ones, to reduce crackling
- **Audio output backend** setting

## 8. Controllers

- **Steam Controller (2026)** support over USB, the wireless puck and Bluetooth LE, on by default **[N, by jlobue10]**
  - Trackpads, gyro, grip buttons, battery and Steam haptics
  - Settings for gyro, trackpads, grips, rumble and Bluetooth haptic strength
- **DualSense haptics** with a compatible host, over Bluetooth on Windows and Linux, and USB on Windows **[N]**
- When several controllers are combined into one player, the stick pushed furthest wins **[N]**

## 9. Command line

- **App:** `--gamepad-ui` (also `--controller-ui` and `--tv-mode`), `--gui-scale`
- **Pacing:** `--vrr`, `--ultra-low-latency`, `--vrr-smooth-frame-timing`, `--timestamp-pacing`
- **Picture:** `--dithering`, `--temporal-dithering`, `--dither-grain`, `--deband`
- **Steam Controller:** `--steam-controller` and related options
- **Codec:** PyroWave added to the video codec choices
- **Tools:** `probe-display` (reports Linux display and VRR details), `--haptics-license`
- Each on/off option also has a `--no-` version

## 10. Troubleshooting and builds

- **Trace paced frames** setting, with ZIP export and a button to open the recordings folder **[N]**
- Trace replay and buffer simulation tools for testing pacing changes **[N]**
- Log writing moved off the streaming threads, so it can't stall them **[N]**
- Large set of automated tests for pacing, rendering, audio and controllers
- **Automated builds** cover Windows and Linux AppImage. The Steam Link and macOS builds were dropped.
- Flatpak packaging with Steam Deck Gaming Mode support **[N]**
- Uses a [fork of moonlight-common-c](https://github.com/xanderfrangos/moonlight-common-c)

## Features that need host support

These stay hidden, do nothing or fall back on a host without support for them:

- PyroWave
- Intra Refresh
- DualSense haptics
- Put PC to Sleep
- Capture-to-display latency
- Host warning messages
- Full Steam Controller features

## Upstream changes not in this fork yet

The last upstream merge was `dc99771b` (2026-11-24). Upstream has 180 newer commits, mostly fixes:

- Pairing and host identity security, including RSA-4096 client keys
- Safer handling of PCs, box art and app lists
- Stream startup, shutdown and reconnect fixes
- Gamepad and mouse input fixes
- Video cropping and color fixes on Windows, macOS and Linux
- Updated dependencies, including OpenSSL and the bundled controller database
