# Performance Graphs

18 graphs over the stream, for frame times, network, decoding, latency and sound. They show and hide together with Tsuki's stats: Ctrl+Alt+Shift+S, Select+L1+R1+X, or our in-stream menu.

## Settings

Each graph can be turned on or off. You can also set the position, size, graph height, history and background, and whether Tsuki's text shows with them. The style follows the launcher Tsuki starts with, unless you pick Desktop or TV.

| Graphs | Need |
| --- | --- |
| Host processing latency | A host that reports it |
| Rendering time, frame queue | Nothing, but they are more exact with our Timestamp Pacing |
| Audio buffer, audio underruns | Our Audio Buffer |
| Capture-to-Display latency | Nothing, but it is an estimate unless the host sends capture times |

A graph without numbers stays empty.

## Known gaps

- **In Tsuki's sandbox,** Tsuki asks whether the graphs may see what other plugins measured, and whether its stats are shown. Without your OK, some graphs stay empty and only Ctrl+Alt+Shift+S shows and hides them. They can't tell which launcher Tsuki starts with, so pick the style yourself. See the [main README](../../README.md#tsukis-sandbox).
- **Dropped by frame pacing** only counts decoded frames. Frames skipped before decoding aren't in any graph.
- The summary at the top names the graphics API, because Tsuki doesn't tell plugins which decoder is running.
- Tsuki's text stats can be hidden, but not moved or restyled.

## Files

| File or folder | What it does |
|---|---|
| `plugin.cpp` | The three plugins in this library: one gets the stream's numbers, one shows the graphs, and one watches for the stats shortcut |
| `measure.h` | Turns the numbers into points on the graphs |
| `card.h` | Paints the graphs. The plugin does this on a separate thread, so that no frame waits for it |
| `core.client-protocol.*.json` | Asks Tsuki for extra numbers, and in the sandbox for those of other plugins. It needs no code |
| The other `*.json` | Tell Tsuki about the plugins and their settings |
| `CMakeLists.txt` | Builds the plugin and the tests |
| `test` | The tests, and a demo |

## Build and install by hand

Set up the tools and get the source as the [main README](../../README.md#build) says. Then build only this plugin, in the repository's folder:

```bash
cmake -S . -B build
cmake --build build --target core.video-draw.xanderfrangos.graphs
```

`build/out/graphs/core-plugins` then has the library, `core.video-draw.xanderfrangos.graphs.dll` or `.so`, and five JSON files. Close Tsuki and copy them into the `core-plugins` folder next to `tsuki`:

```powershell
Copy-Item build\out\graphs\* C:\Tsuki -Recurse -Force     # Windows
```
```bash
cp -R build/out/graphs/. ~/Tsuki/                       # Linux
```

To remove it, delete the same files from `core-plugins`.

## Test

- `ctest --test-dir build -R graphs` tests every graph with fixed numbers. Pictures go to `build/pictures`.
- `test\demo.ps1` plays Tsuki's demo clip with the graphs on, in the copy of Tsuki that `test.ps1` makes. The clip only has numbers for a few of them.
