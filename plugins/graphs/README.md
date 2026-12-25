# Performance Graphs

The fork's 26 performance graphs over a Tsuki stream. `core.video-draw.xanderfrangos.graphs` draws them. `core.session-hooks.xanderfrangos.graphs`, `core.client-protocol.xanderfrangos.graphs` and `core.desktop-input.xanderfrangos.graphs` collect the numbers and watch for the stats shortcut.

They show and hide together with Tsuki's stats: the stats setting, Ctrl+Alt+Shift+S, Select+L1+R1+X, or the in-stream menu. *Show with the stats* picks whether Tsuki's text appears with them.

## What each graph needs

| Graphs | Needs |
| --- | --- |
| Incoming, rendering and decoding frametime, bandwidth, network latency, jitter, both drop counts, incoming smoothness, reassembly, decoding time, queue depth, lateness | Nothing extra |
| Host processing latency | A host that reports it |
| Pacing buffer, presented smoothness, schedule error, smoothing shift, V-blank wait, release to present | The Timestamp Pacing plugin, while it is pacing |
| VRR cadence smoothness | The Timestamp Pacing plugin, and VRR |
| Rendering time | More exact with the Timestamp Pacing plugin |
| Audio buffer, underruns/gaps, device timing | The Audio Buffer plugin |
| Capture to display latency | Measured if the host sends capture times, otherwise marked as estimated |

A graph without numbers stays empty.

## Settings

Which graphs, position, size, graph height, history, background opacity, the stream summary at the top, and the style. *Automatic* style matches the launcher Tsuki starts with: the fork's desktop look, or the fork's Gamepad UI look.

Tsuki allows 32 settings per page, so the five pacing graphs that are left have a second page, *Performance Graphs: pacing*.

## How it works

Tsuki reports frames, totals and the audio clock on a worker thread. The card is painted on a separate thread, about 2 ms each at 1440p, so a picture never waits for it.

`fork/` has the fork's smoothness score, unchanged. `tools/fork-painter` builds the fork's overlay painter, unchanged, and `tools/compare.py` compares its pictures to ours: same size to the pixel in both styles, with slightly smoother lines here.

## Known gaps

- Windows with Tsuki's D3D11 renderer only.
- The summary says *D3D11* where the fork names the decoder. Tsuki doesn't tell plugins which one is running.
- Tsuki's text stats can't be restyled or moved.

## Tests

`graphs` and `graphs-stats` feed fixed numbers in for every graph, check what comes out, and run the finished plugin on a D3D11 device with each way to show the stats. Pictures go to `build/pictures`. `test/demo.ps1` plays Tsuki's demo clip with the graphs on.

**Not tested:** a stream. The demo clip only has numbers for the frame times and a few of the pacing graphs, and Tsuki doesn't open the second page's half for it.
