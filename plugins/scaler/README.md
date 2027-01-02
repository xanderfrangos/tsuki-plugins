# Upscalers and Picture Effects

FSR1, MAKO and LS1 upscaling, debanding and dithering.

**In Tsuki's sandbox, give it a graphics card first:** under Settings → Plugins → Core, pick **Hardware adapter** for it under **GPU for custom shaders**, or your card on Linux. Until then it steps aside, and Tsuki scales the picture. Tsuki gives it the card in streams, but not in its test clip. [Picture Effects for the Sandbox](../picture-effects/README.md) does a part of this without a graphics card. See the [main README](../../README.md#tsukis-sandbox).

It shows up as two plugins in Tsuki. **Keep both on, or turn both off.** The [Gamepad UI](../gamepad-ui/README.md) has one switch for both, except in the sandbox. *Upscalers and Picture Effects* draws the picture and has the settings. *Upscalers and Picture Effects (frame copy)* gives it each decoded frame.

## Settings

| Setting | Default | |
|---|---|---|
| Upscaler | FSR1 | Used when the window is larger than the stream |
| Sharpness | FSR1 20, MAKO 80, LS1 0 | LS1 has five levels, in steps of 25 |
| Debanding | Off | Grain only, Light, Medium or Strong |
| Dithering | Off | Fast or Balanced, to the color depth of your screen |
| Change the dithering pattern every frame | Off | Can shimmer on some LCD screens |

**LS1** needs Lossless Scaling from Steam, and only works with SDR streams. Its shaders are read from there when a stream starts, and never copied. On Linux it also needs Proton, which brings `vkd3d-shader`. If they aren't in Steam's folders, set `MOONLIGHT_LOSSLESS_SCALING_DLL` and `MOONLIGHT_VKD3D_SHADER_PATH`. In the sandbox, pick `Lossless.dll` under **Optional shader files** on the same page instead, and on Linux also `vkd3d-shader` if your system doesn't have it. Pick them again after each update of this plugin.

On a Steam Deck, FSR1 takes 1.4 ms of GPU time per frame from 540p to 800p, and 9.5 ms from 1440p to 4K. LS1 takes 2.2 and 14.1 ms.

## Known gaps

- FSR Frame Smoothing must be off, because this draws over its picture.
- The frame copy costs time even when there is nothing to scale, and PyroWave can't decode straight into GPU memory while it is on.
- Tsuki still scales and draws its picture first, so that time isn't saved.
- HDR streams on an SDR screen get Tsuki's picture.
- HDR hasn't been looked at on a real HDR screen.
- On Linux it can't tell how many colors the screen shows or how bright it gets.

## Files

| File or folder | What it does |
|---|---|
| `plugin.cpp` | Both plugins on Windows, with D3D11 |
| `linux.cpp` | Both plugins on Linux. `gpu.h` is what it needs from a graphics API |
| `opengl.cpp`, `vulkan.cpp` | Draw on Linux: OpenGL for 8-bit streams, Vulkan for PyroWave, 10-bit and 4:4:4 |
| `recipe.h` | Which steps to run and their numbers, for both systems |
| `ls1.h`, `ls1_linux.*` | Read LS1's shaders from Lossless Scaling |
| `convert.hlsl`, `vertex.hlsl`, `blue_noise.h` | Our shaders, and the pattern for dithering |
| `embed.py`, `embed_linux.py` | Pack the shaders into the plugin |
| `windows.cmake`, `linux.cmake` | The build for each system |
| `*.json` | Tell Tsuki about the two plugins and their settings |
| `fork` | The fork's shaders, see [its README](fork/README.md) |
| `CMakeLists.txt` | Builds the plugin and the tests |
| `test` | The tests, and a demo |

## Build and install by hand

Set up the tools and get the source as the [main README](../../README.md#build) says. Then build only this plugin, in the repository's folder:

```bash
cmake -S . -B build
cmake --build build --target core.video-draw.xanderfrangos.scaler
```

`build/out/scaler/core-plugins` then has the library, `core.video-draw.xanderfrangos.scaler.dll` or `.so`, and two JSON files. Close Tsuki and copy them into the `core-plugins` folder next to `tsuki`:

```powershell
Copy-Item build\out\scaler\* C:\Tsuki -Recurse -Force     # Windows
```
```bash
cp -R build/out/scaler/. ~/Tsuki/                       # Linux
```

To remove it, delete the same files from `core-plugins`.

## Test

- `ctest --test-dir build -R scaler -j4` tests the pictures. On Windows it also uses Tsuki's real display code.
- `test\demo.ps1` plays Tsuki's demo clips with each scaler, in the copy of Tsuki that `test.ps1` makes, and saves pictures to `build\pictures`.
