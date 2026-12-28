# Tsuki plugins

Example plugins for [Tsuki](https://github.com/Nonary/Tsuki) on Windows and Linux. They are currently only proofs of concept, meant as a reference for writing other plugins. As of writing, Tsuki is incomplete and these plugins have not been thoroughly tested.

| Plugin | Adds |
| --- | --- |
| [Timestamp Pacing](plugins/timestamp-pacing) | Shows frames at the rhythm the host captured them |
| [Upscalers and Picture Effects](plugins/scaler) | FSR1, MAKO and LS1 upscaling, debanding, dithering |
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
| Draw text and shapes over the stream | `video-draw/1` with `layer` | [graphs](plugins/graphs/plugin.cpp), [common/overlay.h](common/overlay.h) |
| Take keyboard, mouse and touch from the game | `desktop-input/1` with a `video-draw/1` layer | [controllers](plugins/controllers/plugin.cpp) |
| Only watch for a shortcut | `desktop-input/1` with empty `claims` | [graphs](plugins/graphs/desktop-input.xanderfrangos.graphs.json) |
| Read controllers and send rumble | `controller-source/1` | [controllers](plugins/controllers/source.h) |
| Get the stream's numbers | `session-hooks/1` | [graphs](plugins/graphs/plugin.cpp) |
| Ask Tsuki for extra network numbers | `client-protocol/1` | [graphs](plugins/graphs/core.client-protocol.xanderfrangos.graphs.json) |
| Play the sound | `audio-output/1` | [audio-buffer](plugins/audio-buffer/plugin.cpp) |
| Replace the launcher | `launcher-ui/1` | [gamepad-ui](plugins/gamepad-ui/qml/Main.qml) |
| Put several plugins in one library | `library` | [controllers](plugins/controllers/video-draw.xanderfrangos.moonlight-menu.json), [graphs](plugins/graphs/session-hooks.xanderfrangos.graphs.json) |
| Have settings on Tsuki's plugin page | `settings` | [audio-buffer](plugins/audio-buffer/audio-output.xanderfrangos.buffer.json) |
| Change settings during a stream | Nothing yet, so this is ours | [common/live.h](common/live.h) |

Tsuki's guides explain how these work: [core plugins](https://github.com/Nonary/Tsuki/blob/main/docs/core-plugins.md), [drawing](https://github.com/Nonary/Tsuki/blob/main/docs/draw-plugins.md) and [client protocol](https://github.com/Nonary/Tsuki/blob/main/docs/client-protocol.md).

## Install

1. Download the plugins you want from [Releases](https://github.com/xanderfrangos/tsuki-plugins/releases). Each plugin is a separate download: `-windows.zip` for Windows, `-linux.tar.gz` for Linux.
2. Unpack them all into one new folder, anywhere **outside** your Tsuki folder. If you are asked about files with the same name, replace them.
3. In Tsuki, turn off **Sandbox core plugins** under Settings → Diagnostics. See [below](#tsukis-sandbox).
4. Close Tsuki, then follow the steps for your system below.

Your Tsuki folder is the one with `tsuki.exe` in it, or `tsuki` on Linux. The examples use `C:\Tsuki` and `~/Tsuki`.

These plugins need a Tsuki from December 27, 2026 or newer. That is when its program was renamed from `moonlight-7` to `tsuki`.

### Tsuki's sandbox

Tsuki runs core plugins in a sandbox. That only works for the ones it comes with, so these plugins don't run until you turn it off. Then **every** core plugin runs with full access to everything Tsuki can reach, so only install ones you trust.

If Tsuki is set to start with the Gamepad UI while the sandbox is on, it shows a small window instead, where you can turn the sandbox off too.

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

The Gamepad UI only replaces Tsuki's launcher once you use `-Launcher gamepad`. If the sandbox is off, Timestamp Pacing is picked over Tsuki's pacing, unless you picked one yourself before. The script tells you when the sandbox is still on, but doesn't change it.

### Windows, by hand

The script is optional. For each plugin, open its folder inside `out`, such as `out\scaler`, and copy **what is in it** into your Tsuki folder. Let Windows merge the folders. The files should end up like this:

```
C:\Tsuki\tsuki.exe
C:\Tsuki\core-plugins\core.video-draw.xanderfrangos.scaler.dll
```

**For the Gamepad UI,** first make a copy of Tsuki's `UI\core-plugins\launcher-ui.json` named `launcher-ui.json.tsuki`, in the same folder. Skip this if you already have that copy. Then copy what is in `out\gamepad-ui` and replace `launcher-ui.json`. Tsuki now starts with the Gamepad UI.

**For Timestamp Pacing,** also pick it in Tsuki, after turning the sandbox off. Under Settings → Plugins → Core, Tsuki asks which plugin to use for pacing. Until then, Tsuki's pacing is used.

**If Tsuki doesn't start after updating a plugin by hand,** the new version may have dropped a setting you had saved. Installing it with the script clears those.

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

**For Timestamp Pacing,** also pick it in Tsuki, or here, after turning the sandbox off:

```bash
~/Tsuki/tsuki plugins manage choose video-pacing core.vrr.xanderfrangos.timestamp
```

### Remove by hand

1. Close Tsuki.
2. If Tsuki starts with the Gamepad UI, delete `launcher-ui.json` and rename `launcher-ui.json.tsuki` to `launcher-ui.json`. They are in `UI\core-plugins` on Windows and `core-plugins` on Linux. This brings back Tsuki's launcher.
3. Delete the files with `xanderfrangos` in the name from `core-plugins`, and on Windows also from `UI\core-plugins`.
4. Delete the `XanderFrangos` folder, if there is one. It is in `UI\qml` on Windows and in the Tsuki folder on Linux.
5. Turn **Sandbox core plugins** back on in Tsuki, under Settings → Diagnostics.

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

On Windows, `test.ps1 C:\Tsuki` also checks that each plugin loads, in a copy of your Tsuki.
