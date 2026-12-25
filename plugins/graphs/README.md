# Performance Graphs

Graphs over the stream for what Tsuki doesn't show already. `core.video-draw.xanderfrangos.graphs`, with `core.session-hooks.xanderfrangos.graphs` and `core.client-protocol.xanderfrangos.graphs` to collect the numbers.

- **Network frame time**, with a lighter band for single frames, so one late frame isn't averaged away
- **Bandwidth**, everything received and the video inside it
- **Network latency** and jitter
- **Frames lost** on the way and dropped on this PC
- **Decoding time** and the **decode queue**
- **Audio clock drift** and gaps
- **Timestamp Pacing** lateness and buffer, if that plugin is installed

Settings: which graphs, position, size, background opacity, history, and whether they show when a stream starts. The In-Stream Menu plugin can show and hide them during a stream.

For frame pacing on this PC, use Tsuki's frametime graph in the stats display.

## How it works

Tsuki reports arrivals, decoding, totals and the audio clock on a worker thread. The numbers become ten points a second. The card is painted five times a second on a separate thread, about 3 ms each at 1440p, so a picture never waits for it. Handing a finished card to the graphics card takes about 0.5 ms.

## Known gaps

- Windows with Tsuki's D3D11 renderer only.
- Eight of the fork's 26 graphs. The others are either in Tsuki already or measure parts that Tsuki doesn't have.
- No shortcut without the In-Stream Menu plugin.

## Tests

`graphs` feeds fixed numbers in and checks what comes out, then runs the finished plugin on a D3D11 device. It saves pictures to `build/pictures`. `test/demo.ps1` plays Tsuki's demo clip with the graphs on.

**Not tested:** a stream. The demo clip only has numbers for the network frame time and Timestamp Pacing.
