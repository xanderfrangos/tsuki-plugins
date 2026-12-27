# Tsuki plugins

Features from the `moonlight-qt-cui` fork, as plugins for [Tsuki](https://github.com/Nonary/Tsuki) on Windows. The Gamepad UI, controllers, Timestamp Pacing and the Audio Buffer also run on [Linux and SteamOS](linux/README.md). They are proofs of concept: they load in Tsuki, have settings there, and pass tests on one PC. None has been used in a live stream yet.

| Plugin | Adds |
| --- | --- |
| [timestamp-pacing](plugins/timestamp-pacing/README.md) | Shows frames at the rhythm the host captured them |
| [scaler](plugins/scaler/README.md) | FSR1, MAKO and LS1 upscaling, better downscaling, debanding, dithering, grain |
| [audio-buffer](plugins/audio-buffer/README.md) | Adjustable sound buffer with fades instead of clicks |
| [controllers](plugins/controllers/README.md) | Several controllers, in the order of the Controllers page, and an in-stream menu |
| [graphs](plugins/graphs/README.md) | The fork's 26 performance graphs over the stream, and one for the frame queue |
| [gamepad-ui](plugins/gamepad-ui/README.md) | A launcher for controllers and TVs. `install.ps1 -Launcher gamepad` switches to it |

Each page lists the settings, results and known gaps.

## Install

Close Tsuki, then run one of these in PowerShell:

```powershell
.\install.ps1                              # everything, into ..\Tsuki\target\Tsuki
.\install.ps1 timestamp-pacing scaler      # only these
.\install.ps1 -Remove                      # take everything out again
.\install.ps1 -Launcher gamepad            # start Tsuki with the Gamepad UI. "tsuki" switches back
```

Settings are on Tsuki's plugin page and in the Gamepad UI, and apply to the next stream. Some can also change during a stream, from the in-stream menu. Rebuilding Tsuki replaces its folder, so install again after that. Use `-Tsuki <folder>` for a copy somewhere else.

## Build and test

```powershell
.\build.ps1          # into build\plugins
.\test.ps1 -Play     # every check, in about a minute. Shows a fullscreen clip for a few seconds
```

Tests use a separate copy of Tsuki in `build\tsuki`, so your Tsuki isn't touched.

You need:
- `Tsuki` (built, with the `sdk` submodule) beside this folder
- MSYS2 in `C:\msys64` with the UCRT64 versions of gcc, cmake, ninja, python, pkgconf and SDL2
- Qt 6 (the version Tsuki uses) and Visual Studio's C++ tools for `gamepad-ui`, which is skipped without Qt. Pass `-Qt <folder>` to both scripts if it isn't found
- Lossless Scaling in the default Steam folder, for LS1
- For Linux, the packages in [linux/README.md](linux/README.md#build)

Last tested with Tsuki `81bab9d`, Streaming SDK `14ae1e0` and the fork at `3d9f1f65`. Tsuki's plugin rules are new and may change.

## Linux

```powershell
.\new-signing-key.ps1     # once
.\package-linux.ps1       # builds, tests and signs in WSL, into build\linux
```

[linux/README.md](linux/README.md) has the rest.

## Other files

- [notes/tsuki-port-options.md](notes/tsuki-port-options.md): what can be ported, on Windows and Linux, and how
- [notes/fork-features.md](notes/fork-features.md): what the fork adds
- [notes/images](notes/images): test pictures from the scaler proof. Left is Tsuki alone, right is the plugin
- [scaler-proof](scaler-proof): the first test that scaling works as a plugin. `plugins/scaler` replaces it. Run it with `scaler-proof\run.cmd`
- `common`: code shared by the plugins
- `tools`: draws the fork's graphs and menu with the fork's code, to compare ours against

The code uses GPLv3 code and shaders from the fork, so it is under the same license.
