# Tsuki plugins

Example plugins for [Tsuki](https://github.com/Nonary/Tsuki) on Windows and Linux, with features from the [`moonlight-qt-cui`](https://github.com/xanderfrangos/moonlight-qt-cui) fork. They are proofs of concept, meant as a reference for writing other plugins. They pass their tests, but none has been used in a live stream yet.

| Plugin | Adds |
| --- | --- |
| [Timestamp Pacing](plugins/timestamp-pacing/README.md) | Shows frames at the rhythm the host captured them |
| [Upscalers and Picture Effects](plugins/scaler/README.md) | FSR1, MAKO and LS1 upscaling, debanding, dithering |
| [Audio Buffer](plugins/audio-buffer/README.md) | Adjustable sound buffer with fades instead of clicks |
| [Controllers and In-Stream Menu](plugins/controllers/README.md) | Several controllers at once, and a menu over the stream |
| [Performance Graphs](plugins/graphs/README.md) | Graphs over the stream |
| [Gamepad UI](plugins/gamepad-ui/README.md) | A launcher for controllers and TVs |

## Which plugin shows what

| To do this | Tsuki has | Look at |
| --- | --- | --- |
| Choose when each frame is shown | `video-pacing/1` | [timestamp-pacing](plugins/timestamp-pacing/plugin.cpp) |
| Build on another plugin instead of replacing it | `supports` | [timestamp-pacing](plugins/timestamp-pacing/video-pacing.xanderfrangos.timestamp.json) |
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

Tsuki's guides explain how these work: [core plugins](https://github.com/Nonary/Tsuki/blob/main/docs/core-plugins.md), [drawing](https://github.com/Nonary/Tsuki/blob/main/docs/draw-plugins.md) and [client protocol](https://github.com/Nonary/Tsuki/blob/main/docs/client-protocol.md). [AGENTS.md](AGENTS.md) has what they don't mention.

## Install

Download the plugins you want from [Releases](https://github.com/xanderfrangos/tsuki-plugins/releases) and unpack them into one folder. Or [build them](#build), and use these commands in this folder.

Close Tsuki first. Its folder is the one with `moonlight-7` in it. Settings are on Tsuki's plugin page, and apply to the next stream.

**Windows,** with [PowerShell 7](https://aka.ms/powershell):

```powershell
pwsh -ExecutionPolicy Bypass -File install.ps1 C:\Tsuki                        # everything in the folder
pwsh -ExecutionPolicy Bypass -File install.ps1 C:\Tsuki scaler graphs          # only these
pwsh -ExecutionPolicy Bypass -File install.ps1 C:\Tsuki -Launcher gamepad      # start Tsuki with the Gamepad UI. "tsuki" switches back
pwsh -ExecutionPolicy Bypass -File install.ps1 C:\Tsuki -Remove                # take them out again
```

**Linux,** with `build/out` instead of `out` if you built them:

```bash
cp -R out/scaler/. ~/Tsuki/                                                    # the same for the others

cp -n ~/Tsuki/core-plugins/launcher-ui.json ~/Tsuki/core-plugins/launcher-ui.json.tsuki
cp -R out/gamepad-ui/. ~/Tsuki/                                                # Tsuki then starts with the Gamepad UI
```

To leave the Gamepad UI, rename `core-plugins/launcher-ui.json.tsuki` back to `launcher-ui.json`. To remove the plugins, do that first, then delete the files with `xanderfrangos` in the name from `core-plugins`, and the `XanderFrangos` folder.

## Build

```bash
git clone --recurse-submodules https://github.com/xanderfrangos/tsuki-plugins.git
cd tsuki-plugins
cmake -S . -B build
cmake --build build -j
ctest --test-dir build -j4
```

The plugins end up in `build/out`. What you need for this:

**On Windows,** use the UCRT64 terminal of [MSYS2](https://www.msys2.org) with these packages:

```bash
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,python,pkgconf,SDL2,ffmpeg}
```

For the Gamepad UI, also Visual Studio 2022 or newer with the C++ tools, and Qt 6 for MSVC. Say where Qt is before the first `cmake`: `export QTDIR=C:/Qt/6.11.1/msvc2022_64`

**On Linux,** these packages on Debian or Ubuntu:

```bash
sudo apt install g++ cmake pkg-config python3 libsdl2-dev libfreetype-dev libvulkan-dev libegl-dev libgl-dev libopengl-dev glslang-tools spirv-tools spirv-cross
```

For the Gamepad UI, also `qt6-base-dev` and `qt6-declarative-dev`. The Vulkan tests need a Vulkan driver and `vulkan-validationlayers`, and are skipped without them.

Qt must not be newer than the version your Tsuki uses. Without Qt, the Gamepad UI is left out. To build against another Tsuki, add `-DTSUKI=<source folder>`.

On Windows, `test.ps1 C:\Tsuki` also checks that each plugin loads, in a copy of your Tsuki.

## License

[GPLv3](LICENSE), like the fork. The `fork` folders have its code and shaders, and each says where they came from. The fonts in `common/fonts` are under the Open Font License.
