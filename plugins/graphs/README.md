# Performance Graphs

18 graphs over the stream, for frame times, network, decoding, latency and sound. They show and hide together with Tsuki's stats: Ctrl+Alt+Shift+S, Select+L1+R1+X, or our in-stream menu.

## Settings

Each graph can be turned on or off. You can also set the position, size, graph height, history and background, and whether Tsuki's text shows with them. The style follows the launcher Tsuki starts with.

| Graphs | Need |
| --- | --- |
| Host processing latency | A host that reports it |
| Rendering time, frame queue | Nothing, but they are more exact with our Timestamp Pacing |
| Audio buffer, audio underruns | Our Audio Buffer |
| Capture-to-Display latency | Nothing, but it is an estimate unless the host sends capture times |

A graph without numbers stays empty.

## Known gaps

- **Dropped by frame pacing** only counts decoded frames. Frames skipped before decoding aren't in any graph.
- The summary at the top names the graphics API, because Tsuki doesn't tell plugins which decoder is running.
- Tsuki's text stats can be hidden, but not moved or restyled.

## In the code

- `plugin.cpp` has the three plugins in this library: one gets the stream's numbers, one shows the graphs, and one watches for the stats shortcut.
- `core.client-protocol.xanderfrangos.graphs.json` asks Tsuki for extra numbers. It needs no code.
- `measure.h` turns the numbers into graphs. `card.h` paints them, on a separate thread so that no frame waits for it.
- `ctest --test-dir build -R graphs` tests every graph with fixed numbers. Pictures go to `build/pictures`.
- `test\demo.ps1` plays Tsuki's demo clip with the graphs on, in the copy of Tsuki that `test.ps1` makes. The clip only has numbers for a few of them.
