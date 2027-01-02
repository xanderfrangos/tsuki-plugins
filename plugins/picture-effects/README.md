# Picture Effects for the Sandbox

Sharper upscaling, debanding and dithering that also work in Tsuki's sandbox. It draws nothing. It tells Tsuki what to do while Tsuki scales the picture, so it needs no graphics card and adds no extra step.

**Use either this or [Upscalers and Picture Effects](../scaler/README.md), not both.** With both, Tsuki uses neither until you pick one. That one has FSR1, MAKO and LS1, but needs a graphics card, which you have to give it in the sandbox.

## Settings

| Setting | Default | |
|---|---|---|
| Use picture effects | On | |
| Sharper upscaling | On | Used when the window is larger than the stream |
| Debanding | Off | Light, Medium or Strong |
| Dithering | Off | Light or Normal, to the color depth of your screen |

Our [in-stream menu](../controllers/README.md) can change these too. Without the sandbox, that only takes effect with the next stream.

## Known gaps

- On Linux, Tsuki only does this for 8-bit SDR streams and PyroWave.
- It isn't FSR1. Edges get sharper, but no detail is added.

## Files

| File or folder | What it does |
|---|---|
| `plugin.c` | The plugin: turns the settings into a plan for Tsuki |
| `video-draw.*.json` | Tells Tsuki about the plugin and its settings. `effectPlan` is what makes it work without drawing |
| `CMakeLists.txt` | Builds the plugin and the test |
| `test` | Asks the finished plugin for its plan, as Tsuki does |

## Build and install by hand

Set up the tools and get the source as the [main README](../../README.md#build) says. Then build only this plugin, in the repository's folder:

```bash
cmake -S . -B build
cmake --build build --target core.video-draw.xanderfrangos.picture
```

`build/out/picture-effects/core-plugins` then has the library, `core.video-draw.xanderfrangos.picture.dll` or `.so`, and its JSON file. Close Tsuki and copy them into the `core-plugins` folder next to `tsuki`:

```powershell
Copy-Item build\out\picture-effects\* C:\Tsuki -Recurse -Force     # Windows
```
```bash
cp -R build/out/picture-effects/. ~/Tsuki/                       # Linux
```

To remove it, delete the same files from `core-plugins`.

## Test

`ctest --test-dir build -R picture-effects`
