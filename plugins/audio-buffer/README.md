# Audio Buffer

An adjustable sound buffer with the `moonlight-qt-cui` fork's fades, in place of Tsuki's fixed one. Bad network moments become a short fade instead of a click.

## Settings

| Setting | Default | |
|---|---|---|
| Buffer | Automatic | Starts at 20 ms, grows by 10 ms after each gap (up to 80 ms), and shrinks by 5 ms after a minute without one. Or a fixed size from 10 to 80 ms |
| Sound system | Automatic | Windows: WASAPI, DirectSound or WinMM. Linux: PipeWire, PulseAudio or ALSA |

## Results

A 440 Hz tone through a simulated network and sound card, with Tsuki's own rules next to it:

| | Clicks, Tsuki | Clicks, plugin | Gaps, Tsuki | Gaps, plugin | Queued, Tsuki | Queued, plugin |
|---|---|---|---|---|---|---|
| Steady | 1 | 0 | 0 | 0 | 15 ms | 25 ms |
| Packets up to 25 ms late, for a minute | 9 | 0 | 2 | 1 | 14 ms | 34 ms |
| 45 ms stall every 3 seconds | 1 | 0 | 0 | 1 | 45 ms | 53 ms |
| 150 ms arriving at once | 7 | 0 | 1 | 1 | 46 ms | 29 ms |
| Host's sound clock 0.2% fast | 35 | 0 | 0 | 0 | 44 ms | 33 ms |

"Queued" is how much sound is waiting on average, which is the delay it adds.

## Known gaps

- The fork has the Opus decoder stretch the sound over a late packet, which often hides it completely. Tsuki keeps the decoder, so here a late packet that empties the buffer is a short fade out and back in.
- Settings apply when a stream starts.
- It has not been listened to in a live stream.

## Test it

- `ctest --test-dir build -R audio` runs the simulation above.
- `python plugins\audio-buffer\test\worker.py build\tsuki` runs it inside Tsuki's audio worker on your sound device, in the copy that `test.ps1` makes. It only plays silence.
