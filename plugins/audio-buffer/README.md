# Audio Buffer

An adjustable sound buffer, in place of Tsuki's fixed one. When the network stalls, you hear a short fade instead of a click.

## Settings

| Setting | Default | |
|---|---|---|
| Use the adjustable audio buffer | On | |
| Buffer | Automatic | Starts at 20 ms, grows after each gap up to 80 ms, and shrinks after a minute without one. Or a fixed size from 10 to 80 ms |
| Sound system | Automatic | Windows: WASAPI, DirectSound or WinMM. Linux: PipeWire, PulseAudio or ALSA |

## Known gaps

- On a good network it adds about 10 ms of delay compared to Tsuki's buffer.
- The fork can stretch the sound to hide a late packet. Tsuki decodes the sound before a plugin gets it, so here it fades out and back in.
- It hasn't been listened to in a live stream.

## In the code

- `plugin.cpp` is the sound output. It runs in Tsuki's separate audio program, so it must never print to stdout.
- `buffer.h` holds the buffer's rules, without any sound device.
- `ctest --test-dir build -R audio` tests them with a made-up network and sound card.
- `test/worker.py` runs the plugin in Tsuki's audio program and plays silence.
