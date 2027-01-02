# Notes for changing these plugins

What you can't easily see from the code. The READMEs cover building and testing.

## Tsuki

- **A saved setting that the plugin no longer declares is ignored,** but stays saved. `install.ps1` clears those. Older versions of Tsuki didn't start with them.
- **Plugins have to work in Tsuki's sandbox and without it.** The sandbox is on by default. Each library runs there in a separate process with no files, network or real controllers, so our plugins can't reach each other. It has a graphics card only if the user picks one for it, under "GPU for custom shaders". Only plugins in one library whose IDs end alike share a process, and controllers are always apart. Tsuki says so with `STREAMING_OPEN_ISOLATED` when it opens a plugin, and with `STREAMING_DRAW_ACCELERATED` that it has the graphics card. Where nothing is opened, `sandboxed()` in `common/sandbox.h` tells, by the file names Tsuki uses there. Check those when Tsuki changes. `STREAMING_CORE_SANDBOX=on` or `off` sets it for one start of `tsuki`, as the tests do. Never turn off the setting for the user.
- **In the sandbox, a picture plugin may refuse to open, but a frame filter may not.** Tsuki goes on without the first, and ends the stream over the second. The scaler steps aside there without a graphics card, because its shaders then give 3 frames a second. `STREAMING_DRAW_GPU` gives it one in tests. A trial version for the processor got about 60 from 720p to 1440p, with 12 threads.
- **Only ask for `viewer/1` in the sandbox** (`common/viewer.h`). Without it, Tsuki 1.0.8 remembers no answers and would ask at every stream. Newer versions only ask before they reconnect or end the stream. A plugin that asks for `visibility.read` without `samples` gets a separate process, so the graphs need both.
- **`picture-effects` and the scaler can't be installed together.** Both claim `picture.effect`, and Tsuki then uses neither until the user picks one. `install.ps1` keeps the one that is there, and else picks the scaler if it can run. A package has to leave out one of them.
- **Send Tsuki one `viewer/1` request at a time.** It refuses ones less than two seconds apart, and doesn't call the menu while it asks the user. `finished()` in `common/viewer.h` says how a request ended. If that isn't known, never repeat it: it may have been done.
- **The sandboxed launcher isn't told** which plugin was chosen for a job, whether the scaler has a graphics card, or whether LS1's files were picked. So word those as what is needed, not as errors.
- **The Gamepad UI's helper loads in the sandbox too,** but sees no controllers and can't save files. `isolated` in `Main.qml` hides what Tsuki blocks there.
- **A library can only hold one plugin of each kind.** Tsuki asks it for `video-draw/1`, not for an ID. That is why the menu and the graphs can't share one, which they would need to reach each other in the sandbox.
- **Only one plugin can run** for pacing, filters, controllers and audio output, and for the picture effect. That is why scaling, debanding and dithering are one plugin.
- **Timestamp Pacing loads `core.vrr` itself** and passes everything on to it. `core.vrr` claims pacing for itself, so Tsuki would never run both, and `supports` doesn't change that. The user has to pick ours once. Until then, Tsuki uses neither.
- **`core.vrr` refuses to load without its settings.** Tsuki gives us only ours, so `core_vrr.h` has them. Check it when Tsuki updates `core.vrr`.
- **Under Wayland, Timestamp Pacing leaves the timing to `core.vrr`.** Tsuki looks up more functions there in the plugin's library. `linux.cpp` passes on the ones it knows, so add new ones to its list.
- **A saved VRR buffer is text such as `8ms`,** or a number of thousandths of a frame in older settings. Both have to work.
- **Holding a frame delays decoding the next one.** Tsuki does both on one thread, so pacing has to subtract that wait.
- **`TSUKI_REPLACEMENTS` is for signed module updates.** They reach a packaged Tsuki that can't be changed and has the sandbox off, but only as parts that go by the IDs of Tsuki's. The build then makes such versions of three plugins, with settings from `common/file_settings.h`.
- **A signed Tsuki can't have these plugins.** Newer packages, from the 1.0.9 betas on, have a `generation.v1` in their folder. They start from a checked copy of the files they came with. An added plugin is ignored, and one added to that copy, or a changed `launcher-ui.json`, can keep Tsuki from starting. So `install.ps1` refuses, except to remove. A Tsuki built from source isn't signed.
- **Tsuki's plugin repositories can't hold these plugins.** They only take small data files, not native code or launchers.

## Controllers and menu

- They share one library, because only the controller half can keep button presses from the game while the menu is open.
- A controller plugin loses DualSense adaptive triggers, light bar, speaker and detailed haptics. Tsuki sends those straight to its built-in input.
- Tsuki only passes rumble, touch and gyro for player one.
- In the sandbox, only Tsuki can open the menu, for exactly Start+Y. The controller half (`knock.h`) presses that, but is never told whether the menu is open. Don't guess: hiding input then could leave the game without controls. Tsuki itself keeps all controllers from the game while the menu is open.
- Without the sandbox, the menu changes other plugins through `common/live_table.h`. When `set` returns 2, only the next stream uses the new value, and the menu has to say so.
- The launcher and the menu pass notes through files. Each launch has a random `launch` in them, so an answer from an older stream is ignored.
- In the sandbox, controllers come in the order the user set in Tsuki, so `players.h` keeps it.

## Audio Buffer

- It runs in Tsuki's audio worker, which uses stdout to talk to Tsuki. Never print to stdout.
- The worker is a separate process, so audio settings can't change during a stream.

## Gamepad UI

- The helper has to be built with the Qt version Tsuki uses or an older Qt 6, and on Windows with Visual Studio's compiler. The other plugins use GCC, so CMake builds the helper as a separate project there.
- The launcher has to keep working without the helper.
- **Turn the scaler on or off only through `scale()` in `PluginStore.qml`.** It is two plugins, and Tsuki saves them one after the other, so one can fail.
- In the sandbox, Tsuki saves one thing at a time and answers later. So `Scopes.qml` holds changes for a moment, and sends only what changed. Tsuki still asks the user about sharing controllers, so those are saved together when the page closes.
- **Tsuki keeps the settings of a game in both modes,** and applies them to every start, over what the launcher asks for. So read and save them only through `Scopes.qml`. Tsuki refuses to save while a command runs or another window has the focus.
- **Tsuki gets two saved game settings wrong,** in 1.0.8 and the first 1.0.9 beta, and we can't change it. An automatic bitrate (`kbps: 0`) streams at 8 Mbps, and settings without any under `video` keep the game from starting. `patch()` in `StreamOptions.qml` avoids both, and `misread()` finds the ones that Tsuki or others saved. Check them when Tsuki changes.
- In the sandbox, Tsuki opens one settings window every two seconds, and says nothing about the ones it skips. It also skips them while it saves. So open them only through `inTsuki()` in `Main.qml`, which waits for both.
- An update that changes what a plugin may do needs the user's OK. `PluginsPage.qml` shows what changed and passes on its `pin`.
- Tsuki's launcher files are packed in at build time, so both launchers start streams with the same options. Build against the version of Tsuki you install into. Changes to Tsuki's settings can break this.

## Code from elsewhere

- Keep the `fork` folders as they are, so they can be compared with the source. Each has a README that says where it came from and what was changed.
- Never add Lossless Scaling's shaders to this repository, or write them to disk. They are read from the user's copy when a stream starts.

## GitHub builds

- `.github/workflows/build.yml` builds every pull request and every change to `main`, but only runs the quick tests. **Run all of them on a PC before a release.** Pushing a tag such as `v0.1.0` also makes a draft release. Nobody sees it until it is published on GitHub.
- **Update Qt for Windows there when Tsuki does.** On Linux, an older Qt is used on purpose: the helper loads in the Qt version it was built with and in newer ones.
- **MSYS2's SDL2 now runs on SDL3 inside, and Tsuki's doesn't.** The controller code has to work with both.
- A release has to contain the license texts that `.github/package.sh` collects. Add to them when a plugin gets code, fonts or icons from somewhere else.
