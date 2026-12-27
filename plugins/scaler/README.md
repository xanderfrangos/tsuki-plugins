# Upscalers and Picture Effects

FSR1, MAKO and LS1 upscaling, debanding and dithering.

It shows up as two plugins in Tsuki. **Keep both on, or turn both off.** *Upscalers and Picture Effects* draws the picture and has the settings. *Upscalers and Picture Effects (frame copy)* gives it each decoded frame.

## Settings

| Setting | Default | |
|---|---|---|
| Upscaler | FSR1 | Used when the window is larger than the stream |
| Sharpness | FSR1 20, MAKO 80, LS1 0 | LS1 has five levels, in steps of 25 |
| Debanding | Off | Grain only, Light, Medium or Strong |
| Dithering | Off | Fast or Balanced, to the color depth of your screen |
| Change the dithering pattern every frame | Off | Can shimmer on some LCD screens |

**LS1** needs Lossless Scaling from Steam, and only works with SDR streams. Its shaders are read from there when a stream starts, and never copied. On Linux it also needs Proton, which brings `vkd3d-shader`. If they aren't in Steam's folders, set `MOONLIGHT_LOSSLESS_SCALING_DLL` and `MOONLIGHT_VKD3D_SHADER_PATH`.

On a Steam Deck, FSR1 takes 1.4 ms of GPU time per frame from 540p to 800p, and 9.5 ms from 1440p to 4K. LS1 takes 2.2 and 14.1 ms.

## Known gaps

- FSR Frame Smoothing must be off, because this draws over its picture.
- The frame copy costs time even when there is nothing to scale, and PyroWave can't decode straight into GPU memory while it is on.
- Tsuki still scales and draws its picture first, so that time isn't saved.
- HDR streams on an SDR screen get Tsuki's picture.
- HDR hasn't been looked at on a real HDR screen.
- On Linux it can't tell how many colors the screen shows or how bright it gets.

## In the code

- `plugin.cpp` is for Windows, with D3D11. `linux.cpp` is for Linux, with `opengl.cpp` for 8-bit streams, and `vulkan.cpp` for PyroWave, 10-bit and 4:4:4.
- `recipe.h` works out which steps to run and their numbers, for both.
- The shaders are from the fork, see [fork](fork/README.md). `ls1.h` and `ls1_linux.cpp` read the ones from Lossless Scaling.
- `ctest --test-dir build -R scaler -j4` tests the pictures. On Windows it also uses Tsuki's real display code.
- `test\demo.ps1` plays Tsuki's demo clips with each scaler, in the copy of Tsuki that `test.ps1` makes, and saves pictures to `build\pictures`.
