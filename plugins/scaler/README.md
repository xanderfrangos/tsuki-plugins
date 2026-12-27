# Upscalers and Picture Effects

FSR1, MAKO and LS1 upscaling, debanding and dithering from the `moonlight-qt-cui` fork.

It shows up as two plugins in Tsuki. **Keep both on, or turn both off.**
- *Upscalers and Picture Effects* draws the picture and has the settings.
- *Upscalers and Picture Effects (frame copy)* gives it each decoded frame. Without it, the first one does nothing.

## Settings

| Setting | Default | |
|---|---|---|
| Upscaler | FSR1 | Used when the window is larger than the stream |
| Sharpness | FSR1 20, MAKO 80, LS1 0 | The fork's defaults. LS1 has five levels, in steps of 25 |
| Debanding | Off | Grain only, Light, Medium or Strong |
| Dithering | Off | Fast (ordered) or Balanced (blue noise), to the color depth of your screen |
| Change the dithering pattern every frame | Off | |

Tsuki's own picture is used when:
- nothing in the settings applies, such as an upscaler with a 4K stream in a 1440p window
- an HDR stream is shown on an SDR screen
- LS1 is chosen, and Lossless Scaling isn't installed or the stream is HDR

LS1's shaders are read from your Lossless Scaling install when a stream starts. They are never copied.

## Results

Error against a true 1080p picture of rings and thin lines. Lower is better.

| | From 360p | From 720p |
|---|---|---|
| Tsuki alone | 14.7 | 7.9 |
| MAKO | 12.7 | 5.9 |
| FSR1 | 10.2 | 3.8 |
| LS1 | 8.7 | 3.1 |

Time per frame on an RTX 5080, with a 10-bit 4:2:0 stream:

| | CPU | GPU |
|---|---|---|
| FSR1, 1440p to 4K | 0.65 ms | 0.2 ms |
| MAKO, 1440p to 4K | 0.7 ms | 0.1 ms |
| LS1, 1440p to 4K | 0.7 ms | 0.3 ms |
| Debanding, 4K | 1.7 ms | 0.2 ms |

The same on a Steam Deck:

| | CPU | GPU |
|---|---|---|
| FSR1, 540p to 800p | 0.2 ms | 1.4 ms |
| FSR1, 1080p to 1440p | 0.8 ms | 4.3 ms |
| FSR1, 1440p to 4K | 1.3 ms | 9.5 ms |
| MAKO, 1440p to 4K | 1.2 ms | 5.8 ms |
| LS1, 540p to 800p | 0.2 ms | 2.2 ms |
| LS1, 1080p to 1440p | 0.8 ms | 7.9 ms |
| LS1, 1440p to 4K | 1.2 ms | 14.1 ms |

Color edges in H.264 and HEVC streams are closer to the source than Tsuki's, because the plugin accounts for where those codecs place color samples.

## Linux and SteamOS

It draws with OpenGL for 8-bit streams, and Vulkan for PyroWave, 10-bit and 4:4:4.

LS1 needs Lossless Scaling from Steam, and `vkd3d-shader`, which comes with Proton. `MOONLIGHT_LOSSLESS_SCALING_DLL` and `MOONLIGHT_VKD3D_SHADER_PATH` say where they are, if they aren't in Steam's folders.

## Known gaps

- While the frame copy is on, PyroWave can't decode straight into GPU memory, even if no scaling happens.
- FSR Frame Smoothing must be off. This draws over the picture it makes.
- Tsuki still scales and draws its own picture first, so that time isn't saved.
- HDR was only tested by telling Tsuki's display code that the screen is HDR. It has not been looked at on a real one.
- Settings apply when a stream starts.
- On Linux it can't tell how many colors the screen shows or how bright it gets.

## Test it

- `ctest --test-dir build -R scaler -j 6` checks colors, scaling, effects, HDR, resizing and leaks in Tsuki's real display code on Windows.
- `test/test_pictures.cpp` checks the same on a made-up screen, on Windows and Linux. `TSUKI_TEST_SAVE` and `TSUKI_TEST_COMPARE` compare the pictures of two systems.
- `test\demo.ps1` plays Tsuki's demo clips with each scaler in the copy that `test.ps1` makes, and saves pictures to `build\pictures`. `-Clip 720p` is the one for upscaling.
