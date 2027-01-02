# Tsuki plugins

Example plugins for [Tsuki](https://github.com/Nonary/Tsuki) on Windows and Linux. They are currently only proofs of concept, meant as a reference for writing other plugins. As of writing, Tsuki is incomplete and these plugins have not been thoroughly tested.

| Plugin | Adds |
| --- | --- |
| [Timestamp Pacing](plugins/timestamp-pacing) | Shows frames at the rhythm the host captured them |
| [Upscalers and Picture Effects](plugins/scaler) | FSR1, MAKO and LS1 upscaling, debanding, dithering |
| [Picture Effects for the Sandbox](plugins/picture-effects) | Sharper upscaling, debanding and dithering, also in Tsuki's sandbox |
| [Audio Buffer](plugins/audio-buffer) | Adjustable sound buffer with fades instead of clicks |
| [Controllers and In-Stream Menu](plugins/controllers) | Several controllers at once, and a menu over the stream |
| [Performance Graphs](plugins/graphs/) | Graphs over the stream |
| [Gamepad UI](plugins/gamepad-ui) | A launcher for controllers and TVs |

## Which plugin shows what

| To do this | Tsuki has | Look at |
| --- | --- | --- |
| Choose when each frame is shown | `video-pacing/1` | [timestamp-pacing](plugins/timestamp-pacing/plugin.cpp) |
| Take over from a part of Tsuki, and still use it | `claims`, and loading that part's library | [timestamp-pacing](plugins/timestamp-pacing/core_vrr.h) |
| Get each decoded frame | `video-filter/1` | [scaler](plugins/scaler/plugin.cpp) |
| Change the whole picture | `video-draw/1` with `effect` | [scaler](plugins/scaler/plugin.cpp) |
| Have Tsuki change the picture, without the graphics card | `effectPlan` | [picture-effects](plugins/picture-effects/plugin.c) |
| Draw text and shapes over the stream | `video-draw/1` with `layer` | [graphs](plugins/graphs/plugin.cpp), [common/overlay.h](common/overlay.h) |
| Take keyboard, mouse and touch from the game | `desktop-input/1` with a `video-draw/1` layer | [controllers](plugins/controllers/plugin.cpp) |
| Only watch for a shortcut | `desktop-input/1` with empty `claims` | [graphs](plugins/graphs/desktop-input.xanderfrangos.graphs.json) |
| Read controllers and send rumble | `controller-source/1` | [controllers](plugins/controllers/source.h) |
| Get the stream's numbers | `session-hooks/1` | [graphs](plugins/graphs/plugin.cpp) |
| Ask Tsuki for extra network numbers | `client-protocol/1` | [graphs](plugins/graphs/core.client-protocol.xanderfrangos.graphs.json) |
| Ask Tsuki to do something in its sandbox, or for what other plugins measured | `viewer` in `client-protocol/1` | [common/viewer.h](common/viewer.h), [controllers](plugins/controllers/core.client-protocol.xanderfrangos.moonlight-menu.json) |
| Play the sound | `audio-output/1` | [audio-buffer](plugins/audio-buffer/plugin.cpp) |
| Replace the launcher | `launcher-ui/1` | [gamepad-ui](plugins/gamepad-ui/qml/Main.qml) |
| Put several plugins in one library | `library` | [controllers](plugins/controllers/video-draw.xanderfrangos.moonlight-menu.json), [graphs](plugins/graphs/session-hooks.xanderfrangos.graphs.json) |
| Have settings on Tsuki's plugin page | `settings` | [audio-buffer](plugins/audio-buffer/audio-output.xanderfrangos.buffer.json) |
| Change settings during a stream | `liveSettings`, and ours without the sandbox | [timestamp-pacing](plugins/timestamp-pacing/tell.h), [common/live.h](common/live.h) |

Tsuki's guides explain how these work: [core plugins](https://github.com/Nonary/Tsuki/blob/main/docs/core-plugins.md), [drawing](https://github.com/Nonary/Tsuki/blob/main/docs/draw-plugins.md) and [client protocol](https://github.com/Nonary/Tsuki/blob/main/docs/client-protocol.md).

## Install

1. Download the plugins you want from [Releases](https://github.com/xanderfrangos/tsuki-plugins/releases). Each plugin is a separate download: `-windows.zip` for Windows, `-linux.tar.gz` for Linux.
2. Unpack them all into one new folder, anywhere **outside** your Tsuki folder. If you are asked about files with the same name, replace them.
3. Close Tsuki, then follow the steps for your system below.

Your Tsuki folder is the one with `tsuki.exe` in it, or `tsuki` on Linux. The examples use `C:\Tsuki` and `~/Tsuki`.

These plugins need Tsuki 1.0.8 or newer, but not a signed version. Update all of them together with Tsuki.

### Signed versions of Tsuki

Newer downloads of Tsuki, starting with the 1.0.9 betas, are signed. They have a file named `generation.v1` in the Tsuki folder. **These plugins can't be installed there.** A signed Tsuki makes a checked copy of the files it came with, and starts from that. It ignores plugins you add, and it may not start at all if you make the Gamepad UI the launcher. The install script stops before it changes anything.

Use Tsuki 1.0.8 instead, or [build Tsuki](https://github.com/Nonary/Tsuki) yourself. If your Tsuki already has these plugins, remove them before you update it to a signed version.

### Tsuki's sandbox

Tsuki runs each plugin in a sandbox, without access to your files, the network or other plugins, and with a graphics card only if you give it one. Most of these plugins work there, but not everything in them:

| Plugin | In the sandbox |
| --- | --- |
| Timestamp Pacing | Works |
| Upscalers and Picture Effects | **Off until you give it a graphics card:** in Tsuki, under Settings → Plugins → Core → **GPU for custom shaders**. LS1 also needs `Lossless.dll` there, under **Optional shader files**. Without a graphics card, use Picture Effects for the Sandbox instead |
| Audio Buffer | Works |
| Controllers | Work. For touchpad, gyro and battery, share the controller on the Gamepad UI's Controllers page |
| In-Stream Menu | Works, without the Guide button, mouse mode and VRR. Tsuki's controls have those, with Start+Select+X |
| Performance Graphs | Work |
| Gamepad UI | Works. Settings of plugins open in Tsuki's window |

**Tsuki asks you first** before the menu ends the session, or reconnects the stream to change V-Sync or the bitrate. All of this, and some of the numbers in the graphs, only work in streams that are started from a launcher.

Tsuki 1.0.8 asks more often: before the menu changes a plugin's settings, and when a stream starts with the menu or the graphs, once for each game and again after an update of the plugin. Without your OK, controllers can't open the menu there, and the graphs have fewer numbers.

For all of it, turn off **Sandbox core plugins** in Tsuki under Settings → Diagnostics, and restart Tsuki. From the Gamepad UI, F10 opens Tsuki's launcher. Then **every** core plugin runs with full access to everything Tsuki can reach, so only do this if you trust all the ones you have.

### Windows, with the install script

The script, `install.ps1`, is already in every ZIP, so there is nothing else to download. Leave it where you unpacked it, next to the `out` folder. It needs [PowerShell 7](https://aka.ms/powershell).

Open a terminal in the folder you unpacked to, and run:

```powershell
pwsh -ExecutionPolicy Bypass -File install.ps1 C:\Tsuki
```

This installs every plugin you unpacked there. You can also run it like this:

```powershell
pwsh -ExecutionPolicy Bypass -File install.ps1 C:\Tsuki scaler graphs          # only install these
pwsh -ExecutionPolicy Bypass -File install.ps1 C:\Tsuki -Launcher gamepad      # install the Gamepad UI and start Tsuki with it
pwsh -ExecutionPolicy Bypass -File install.ps1 C:\Tsuki -Launcher tsuki        # start with Tsuki's launcher again
pwsh -ExecutionPolicy Bypass -File install.ps1 C:\Tsuki -Remove                # remove every plugin you unpacked there
```

The Gamepad UI only replaces Tsuki's launcher once you use `-Launcher gamepad`. Timestamp Pacing is picked over Tsuki's pacing, unless you picked one yourself before. Tsuki can't use `scaler` and `picture-effects` together, so the script keeps the one you have. At first you get `picture-effects` while the sandbox is on, and else `scaler`, unless you name one. To switch, remove one by name and install the other. The script doesn't change the sandbox or give a plugin the graphics card.

### Windows, by hand

The script is optional. For each plugin, open its folder inside `out`, such as `out\scaler`, and copy **what is in it** into your Tsuki folder. Let Windows merge the folders. The files should end up like this:

```
C:\Tsuki\tsuki.exe
C:\Tsuki\core-plugins\core.video-draw.xanderfrangos.scaler.dll
```

**For the Gamepad UI,** first make a copy of Tsuki's `UI\core-plugins\launcher-ui.json` named `launcher-ui.json.tsuki`, in the same folder. Skip this if you already have that copy. Then copy what is in `out\gamepad-ui` and replace `launcher-ui.json`. Tsuki now starts with the Gamepad UI.

**For Timestamp Pacing,** also pick it in Tsuki. Under Settings → Plugins → Core, Tsuki asks which plugin to use for pacing. Until then, it uses none.

### Linux

There is no script for Linux. In the folder you unpacked to, copy each plugin into your Tsuki folder:

```bash
cp -R out/scaler/. ~/Tsuki/          # the same for the others, except gamepad-ui
```

**For the Gamepad UI,** keep a copy of Tsuki's launcher file first. Tsuki then starts with the Gamepad UI:

```bash
cp -n ~/Tsuki/core-plugins/launcher-ui.json ~/Tsuki/core-plugins/launcher-ui.json.tsuki
cp -R out/gamepad-ui/. ~/Tsuki/
```

**For Timestamp Pacing,** also pick it in Tsuki, or here:

```bash
~/Tsuki/tsuki plugins manage choose video-pacing core.vrr.xanderfrangos.timestamp
```

### Remove by hand

1. Close Tsuki.
2. If Tsuki starts with the Gamepad UI, delete `launcher-ui.json` and rename `launcher-ui.json.tsuki` to `launcher-ui.json`. They are in `UI\core-plugins` on Windows and `core-plugins` on Linux. This brings back Tsuki's launcher.
3. Delete the files with `xanderfrangos` in the name from `core-plugins`, and on Windows also from `UI\core-plugins`.
4. Delete the `XanderFrangos` folder, if there is one. It is in `UI\qml` on Windows and in the Tsuki folder on Linux.
5. If you gave the scaler a graphics card, take it away under Settings → Plugins → Core.
6. If you turned off **Sandbox core plugins** in Tsuki, turn it back on under Settings → Diagnostics.

## Build

```bash
git clone --recurse-submodules https://github.com/xanderfrangos/tsuki-plugins.git
cd tsuki-plugins
cmake -S . -B build
cmake --build build -j
ctest --test-dir build -j4
```

The plugins end up in `build/out`. To install them, follow the steps [above](#install) from the repository's folder. The script finds `build/out` by itself. By hand, use `build/out` instead of `out`.

What you need to build them:

**On Windows,** use the UCRT64 terminal of [MSYS2](https://www.msys2.org) with these packages:

```bash
pacman -S --needed git mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,python,pkgconf,SDL2,ffmpeg}
```

For the Gamepad UI, also Visual Studio 2022 or newer with the C++ tools, and Qt 6 for MSVC. Say where Qt is before the first `cmake`: `export QTDIR=C:/Qt/6.11.1/msvc2022_64`

**On Linux,** these packages on Debian or Ubuntu:

```bash
sudo apt install git g++ cmake pkg-config python3 libsdl2-dev libfreetype-dev libvulkan-dev libegl-dev libgl-dev libopengl-dev glslang-tools spirv-tools spirv-cross
```

For the Gamepad UI, also `qt6-base-dev` and `qt6-declarative-dev`. It needs Qt 6.5 or newer. The Vulkan tests need a Vulkan driver and `vulkan-validationlayers`, and are skipped without them.

Qt must not be newer than the version your Tsuki uses. Without Qt, the Gamepad UI is left out. To build against another Tsuki, add `-DTSUKI=<source folder>`.

On Windows, `test.ps1 C:\Tsuki` also checks that each plugin loads with the sandbox on and off, in a copy of your Tsuki.
