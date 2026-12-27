# Tsuki plugins

Features from the `moonlight-qt-cui` fork, as plugins for [Tsuki](https://github.com/Nonary/Tsuki) on Windows and Linux. They are proofs of concept, mainly to look at when writing other plugins. They load in Tsuki, have settings there, and pass tests on a few PCs. None has been used in a live stream yet.

| Plugin | Adds |
| --- | --- |
| [timestamp-pacing](plugins/timestamp-pacing/README.md) | Shows frames at the rhythm the host captured them |
| [scaler](plugins/scaler/README.md) | FSR1, MAKO and LS1 upscaling, debanding, dithering |
| [audio-buffer](plugins/audio-buffer/README.md) | Adjustable sound buffer with fades instead of clicks |
| [controllers](plugins/controllers/README.md) | Several controllers, in the order of the Controllers page, and an in-stream menu |
| [graphs](plugins/graphs/README.md) | Performance graphs over the stream, after the fork's |
| [gamepad-ui](plugins/gamepad-ui/README.md) | A launcher for controllers and TVs |

Each page lists the settings, results and known gaps.

## Build

Get the plugins with Tsuki's source, which they are built against:

```bash
git clone --recurse-submodules https://github.com/xanderfrangos/tsuki-plugins.git
cd tsuki-plugins
```

Then build and test:

```bash
cmake -S . -B build
cmake --build build -j
ctest --test-dir build -j4
```

Each plugin ends up in `build/out`, laid out like the Tsuki folder it goes into.

**On Windows,** use the UCRT64 terminal of [MSYS2](https://www.msys2.org) with these packages:

```bash
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,python,pkgconf,SDL2,ffmpeg}
```

The Gamepad UI also needs Visual Studio 2022 or newer with the C++ tools, and Qt 6 for MSVC. Say where Qt is before the first `cmake`, or the Gamepad UI is left out: `export QTDIR=C:/Qt/6.11.1/msvc2022_64`

**On Linux,** these are the packages on Debian and Ubuntu:

```bash
sudo apt install g++ cmake pkg-config python3 libsdl2-dev libfreetype-dev libvulkan-dev libegl-dev libgl-dev glslang-tools spirv-tools spirv-cross
```

The Gamepad UI also needs Qt 6 with Qt Quick (`qt6-base-dev`, `qt6-declarative-dev`), and is left out without it. The tests that end in `-vulkan` need a Vulkan driver and `vulkan-validationlayers`, and are skipped without them.

On both, use the same Qt version as your Tsuki. To build against another Tsuki, add `-DTSUKI=<source folder>`.

## Install

Close Tsuki first. Its folder is the one with `moonlight-7` in it. Settings are on Tsuki's plugin page, and apply to the next stream.

**Windows,** in PowerShell 7:

```powershell
.\install.ps1 C:\Tsuki                              # everything
.\install.ps1 C:\Tsuki timestamp-pacing scaler      # only these
.\install.ps1 C:\Tsuki -Launcher gamepad            # start Tsuki with the Gamepad UI. "tsuki" switches back
.\install.ps1 C:\Tsuki -Remove                      # take everything out again
```

**Linux:**

```bash
cmake --install build --prefix ~/Tsuki                            # everything but the Gamepad UI
cmake --install build --prefix ~/Tsuki --component scaler         # only this one
cmake --install build --prefix ~/Tsuki --component gamepad-ui     # and start Tsuki with it
```

To leave the Gamepad UI, rename `core-plugins/launcher-ui.json.tsuki` back to `launcher-ui.json`. To remove the plugins, do that first, then delete the files with `xanderfrangos` in the name from `core-plugins`, and the `XanderFrangos` folder.

`.\test.ps1 C:\Tsuki` checks on Windows that each plugin loads, in a copy of your Tsuki.

## Layout

- `plugins`: one folder per plugin, with its code, settings and tests
- `common`: code shared by the plugins
- `external/Tsuki`: Tsuki's source, at the version the plugins were last tested with
- `fork` folders: code from [moonlight-qt-cui](https://github.com/xanderfrangos/moonlight-qt-cui) that the plugins are built from
- [AGENTS.md](AGENTS.md): what to know about Tsuki before changing a plugin

The code uses GPLv3 code and shaders from the fork, so it is under the same license.
