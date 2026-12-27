# Performance Graphs

18 performance graphs over a Tsuki stream: 17 of the fork's 26, and one for the frame queue. The others showed how the pacing and sound code work inside, or repeated another graph. `core.video-draw.xanderfrangos.graphs` draws them. `core.session-hooks.xanderfrangos.graphs`, `core.client-protocol.xanderfrangos.graphs` and `core.desktop-input.xanderfrangos.graphs` collect the numbers and watch for the stats shortcut.

They show and hide together with Tsuki's stats: the stats setting, Ctrl+Alt+Shift+S, Select+L1+R1+X, or the in-stream menu. *Show with the stats* picks whether Tsuki's text appears with them.

## What each graph needs

| Graphs | Needs |
| --- | --- |
| Incoming and rendering frametime, frametime variation, bandwidth, network latency and its variance, both drop counts, host pacing, frame reassembly, decoding time, decoder queue depth | Nothing extra |
| Host processing latency | A host that reports it |
| Rendering time, frame queue | More exact with the Timestamp Pacing plugin |
| Audio buffer, underruns/gaps | The Audio Buffer plugin |
| Capture-to-Display latency | Measured if the host sends capture times, otherwise marked as estimated |

A graph without numbers stays empty.

## Names

Graphs that show the same thing as one of Tsuki's text stats have the same name.

- **Dropped by frame pacing** counts decoded frames that were never shown. Frames skipped before decoding aren't in any graph.
- **Decoder queue depth** is how many frames wait to be decoded. **Frame queue** is how long a frame waits after that. Without the Timestamp Pacing plugin it includes copying the frame to the graphics card.
- **Host pacing** covers the history and tolerance of Tsuki's VRR settings, or 20 seconds and 0.5 ms without VRR.
- **Capture-to-Render**, **Capture-to-Present** or **Capture-to-Submit** depends on what could be measured: when the frame was shown, a refresh it was matched to, or when it was handed to Windows. With V-Sync and no VRR it says **Capture-to-Display** until there is a refresh to match.
- **Bandwidth** includes error correction and other overhead. Tsuki's *Received video* is the number beside it.

## Settings

Which graphs, position, size, graph height, history, background opacity, and the stream summary at the top. The style matches the launcher Tsuki starts with: the fork's desktop look, or the fork's Gamepad UI look.

## How it works

Tsuki reports frames, totals and the audio clock on a worker thread. The card is painted on a separate thread, about 2 ms each at 1440p, so a picture never waits for it.

The host pacing score is Tsuki's code, from the Tsuki source that the plugins are built against. `tools/fork-painter` builds the fork's overlay painter, unchanged, and `tools/compare.py` compares its pictures to ours: same size to the pixel in both styles, with slightly smoother lines and some other names here.

## Known gaps

- On Linux they need [an AppImage with them in it](../../linux/README.md#graphs-in-stream-menu-and-scaler).
- The summary names the graphics API, such as *D3D11*, where the fork names the decoder. Tsuki doesn't tell plugins which one is running.
- Tsuki's text stats can't be restyled or moved.

## Tests

`graphs` and `graphs-stats` feed fixed numbers in for every graph, check what comes out, and run the finished plugin on a D3D11 device with each way to show the stats. Pictures go to `build/pictures`. `test/demo.ps1` plays Tsuki's demo clip with the graphs on.

**Not tested:** a stream. The demo clip only has numbers for a few of the graphs.
