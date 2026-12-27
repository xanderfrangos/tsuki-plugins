# Upscalers and Picture Effects

FSR1, MAKO and LS1 upscaling, better downscaling, debanding, dithering and blue noise grain from the `moonlight-qt-cui` fork.

It shows up as two plugins in Tsuki. **Keep both on, or turn both off.**
- *Upscalers and Picture Effects* draws the picture and has the settings.
- *Upscalers and Picture Effects (frame copy)* gives it each decoded frame. Without it, the first one does nothing.

## Settings

| Setting | Default | |
|---|---|---|
| Upscaler | FSR1 | Used when the window is larger than the stream |
| Sharpness | FSR1 20, MAKO 80, LS1 0 | The fork's defaults. LS1 has five levels, in steps of 25 |
| Downscaling filter | Off | Bicubic (softest), Mitchell or Lanczos (sharpest). Used when the window is smaller than the stream |
| Debanding | Off | Grain only, Light, Medium or Strong |
| Dithering | Off | Fast (ordered) or Balanced (blue noise), to the color depth of your screen |
| Change the dithering pattern every frame | Off | |
| Blue noise grain | Off | Light, Medium or Strong |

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

At the spots the proof measured, the scores are the same as the proof's. These are higher at 720p because the proof only looked at every third pixel, which are the easiest ones at that size.

Time per frame on an RTX 5080, with a 10-bit 4:2:0 stream:

| | CPU, plugin | CPU, proof | GPU |
|---|---|---|---|
| FSR1, 1440p to 4K | 0.65 ms | 1.5 ms | 0.2 ms |
| MAKO, 1440p to 4K | 0.7 ms | 1.4 ms | 0.1 ms |
| LS1, 1440p to 4K | 0.7 ms | 1.4 ms | 0.3 ms |
| Lanczos, 4K to 1440p | 1.4 ms | 4.1 ms | 0.2 ms |
| Grain, 4K | 1.6 ms | 3.2 ms | 0.1 ms |
| Debanding, 4K | 1.7 ms | 3.2 ms | 0.2 ms |

Color edges in H.264 and HEVC streams are closer to the source than Tsuki's, because the plugin accounts for where those codecs place color samples.

## Known gaps

- While the frame copy is on, PyroWave can't decode straight into GPU memory, even if no scaling happens.
- FSR Frame Smoothing must be off. This draws over the picture it makes.
- Tsuki still scales and draws its own picture first, so that time isn't saved.
- HDR was only tested by telling Tsuki's display code that the screen is HDR. It has not been looked at on a real one.
- Settings apply when a stream starts.
- On Linux it needs [an AppImage with it in it](../../linux/README.md#graphs-in-stream-menu-and-scaler). There it can't tell how many colors the screen shows or how bright it gets.

## Test it

- `ctest --test-dir build\cmake -R scaler -j 6` checks colors, scaling, effects, HDR, resizing and leaks in Tsuki's real display code.
- `test/test_pictures.cpp` checks the same on a made-up screen, on Windows and Linux. `TSUKI_TEST_SAVE` and `TSUKI_TEST_COMPARE` compare the pictures of two systems.
- `test\demo.ps1` plays Tsuki's demo clips in the test copy with each scaler and saves pictures to `build\pictures`. `-Clip 720p` is the one for upscaling.
