# Linux

```bash
bash linux/build.sh <Tsuki source folder> <build folder>
```

This builds every plugin and runs the tests that need no game PC. Tsuki's source needs its `sdk` submodule.

**There are no install steps yet.** What each part needs:

| Made in the build folder | What it is | Installing |
| --- | --- | --- |
| `drawing/core.*.so` | Graphs, scaler, and controllers with the in-stream menu | Goes into `core-plugins` beside `moonlight-7`, with the JSON files from the plugin's folder |
| `out/controllers.so`, `out/timestamp.so`, `out/audio.so` | Controllers without the menu, Timestamp Pacing, Audio Buffer | Not possible by copying yet. They use the IDs of the parts of Tsuki they take the place of |
| `out/launcher.rcc`, `out/qml` | The Gamepad UI and its native half | No steps written yet |

## You need

- What Tsuki needs to build, including the same version of Qt 6
- `libsdl2-dev`, `libfreetype-dev`, `libvulkan-dev`, `libegl-dev`, `glslang-tools`, `spirv-tools` and `spirv-cross`
- For the tests that end in `-vulkan`: a Vulkan driver, such as `mesa-vulkan-drivers`, and `vulkan-validationlayers`. They are skipped without

## Good to know

- **Controllers:** DualSense adaptive triggers, light bar, speaker and detailed haptics don't work with this plugin.
- **Graphs, menu and scaler** draw with OpenGL for 8-bit streams, and Vulkan for PyroWave, 10-bit and 4:4:4.
- **LS1** needs Lossless Scaling from Steam and only works with SDR streams. Its shaders are read when a stream starts and translated by `vkd3d-shader`, which comes with Proton. `MOONLIGHT_LOSSLESS_SCALING_DLL` and `MOONLIGHT_VKD3D_SHADER_PATH` say where both are, if they aren't in Steam's folders.
- **The scaler copies each frame,** even when there is nothing to scale. Turn both of its halves off when you don't use it.

Time per frame for the scaler on a Steam Deck, with a 10-bit 4:2:0 stream:

| | CPU | GPU |
|---|---|---|
| FSR1, 540p to 800p | 0.2 ms | 1.4 ms |
| FSR1, 1080p to 1440p | 0.8 ms | 4.3 ms |
| FSR1, 1440p to 4K | 1.3 ms | 9.5 ms |
| MAKO, 1440p to 4K | 1.2 ms | 5.8 ms |
| LS1, 540p to 800p | 0.2 ms | 2.2 ms |
| LS1, 1080p to 1440p | 0.8 ms | 7.9 ms |
| LS1, 1440p to 4K | 1.2 ms | 14.1 ms |

**Not tested:** a stream, PyroWave and HDR streams with the graphs, the menu or the scaler, and how Timestamp Pacing looks on a real screen.
