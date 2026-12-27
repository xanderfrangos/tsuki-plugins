# Notes for changing these plugins

What you can't easily see from the code. The READMEs cover building and testing.

## Tsuki

- **Removing or renaming a setting can stop Tsuki from starting.** It refuses to start while a value is saved that the plugin no longer declares. `install.ps1` clears those, but copying files by hand doesn't.
- **Only one plugin can run** for pacing, filters, controllers and audio output, and for the picture effect. That is why scaling, debanding and dithering are one plugin.
- **Timestamp Pacing runs together with `core.vrr`** by declaring that it supports it. Check the version range in both of its JSON files when Tsuki updates `core.vrr`.
- **Under Wayland, Timestamp Pacing has to step aside.** Tsuki looks up more functions there in the library that times the frames, and only `core.vrr` has them.
- **Holding a frame delays decoding the next one.** Tsuki does both on one thread, so pacing has to subtract that wait.
- **`TSUKI_REPLACEMENTS` is for signed module updates.** They reach a packaged Tsuki that can't be changed, but only as parts that go by the IDs of Tsuki's. The build then makes such versions of three plugins, with settings from `common/file_settings.h`.
- **Tsuki's plugin repositories can't hold these plugins.** They only take small data files, not native code or launchers.

## Controllers and menu

- They share one library, because only the controller half can keep button presses from the game while the menu is open.
- A controller plugin loses DualSense adaptive triggers, light bar, speaker and detailed haptics. Tsuki sends those straight to its built-in input.
- Tsuki only passes rumble, touch and gyro for player one.

## Audio Buffer

- It runs in Tsuki's audio worker, which uses stdout to talk to Tsuki. Never print to stdout.
- The worker is a separate process, so audio settings can't change during a stream.

## Gamepad UI

- The helper has to be built with the Qt version Tsuki uses or an older Qt 6, and on Windows with Visual Studio's compiler. The other plugins use GCC, so CMake builds the helper as a separate project there.
- The launcher has to keep working without the helper.
- Tsuki's launcher files are packed in at build time, so both launchers start streams with the same options. Build against the version of Tsuki you install into. Changes to Tsuki's settings can break this.

## Code from elsewhere

- Keep the `fork` folders as they are, so they can be compared with the source. Each has a README that says where it came from and what was changed.
- Never add Lossless Scaling's shaders to this repository, or write them to disk. They are read from the user's copy when a stream starts.

## GitHub builds

- `.github/workflows/build.yml` builds every pull request and every change to `main`, but only runs the quick tests. **Run all of them on a PC before a release.** Pushing a tag such as `v0.1.0` also makes a draft release. Nobody sees it until it is published on GitHub.
- **Update Qt for Windows there when Tsuki does.** On Linux, an older Qt is used on purpose: the helper loads in the Qt version it was built with and in newer ones.
- **MSYS2's SDL2 now runs on SDL3 inside, and Tsuki's doesn't.** The controller code has to work with both.
- A release has to contain the license texts that `.github/package.sh` collects. Add to them when a plugin gets code, fonts or icons from somewhere else.
