# Audio Buffer

An adjustable sound buffer, in place of Tsuki's fixed one. When the network stalls, you hear a short fade instead of a click.

## Settings

| Setting | Default | |
|---|---|---|
| Use the adjustable audio buffer | On | |
| Buffer | Automatic | Starts at 20 ms, grows after each gap up to 80 ms, and shrinks after a minute without one. Or a fixed size from 10 to 80 ms |
| Sound system | Automatic | Windows: WASAPI, DirectSound or WinMM. Linux: PipeWire, PulseAudio or ALSA |

## Known gaps

- In Tsuki's sandbox on Windows, it hands over sound 20 ms at a time instead of 10, which adds some delay. Smaller pieces leave gaps there.
- On a good network it adds about 10 ms of delay compared to Tsuki's buffer.
- The fork can stretch the sound to hide a late packet. Tsuki decodes the sound before a plugin gets it, so here it fades out and back in.
- It hasn't been listened to in a live stream.

## Files

| File or folder | What it does |
|---|---|
| `plugin.cpp` | The plugin: opens the sound device and plays what is in the buffer. It runs in Tsuki's separate audio program, so it must never print to stdout |
| `buffer.h` | The buffer's rules: when it grows, shrinks and fades. No sound device needed |
| `audio-output.*.json` | Tells Tsuki about the plugin and its settings. `linux` has the one for Linux, with other sound systems |
| `CMakeLists.txt` | Builds the plugin and the tests |
| `test` | A test with a made-up network and sound card, and one in Tsuki's audio program |

## Build and install by hand

Set up the tools and get the source as the [main README](../../README.md#build) says. Then build only this plugin, in the repository's folder:

```bash
cmake -S . -B build
cmake --build build --target core.audio-output.xanderfrangos.buffer
```

`build/out/audio-buffer/core-plugins` then has the library, `core.audio-output.xanderfrangos.buffer.dll` or `.so`, and its JSON file. Close Tsuki and copy them into the `core-plugins` folder next to `tsuki`:

```powershell
Copy-Item build\out\audio-buffer\* C:\Tsuki -Recurse -Force     # Windows
```
```bash
cp -R build/out/audio-buffer/. ~/Tsuki/                       # Linux
```

To remove it, delete the same files from `core-plugins`.

## Test

- `ctest --test-dir build -R audio` tests the buffer.
- `python plugins/audio-buffer/test/worker.py C:\Tsuki` runs the installed plugin in Tsuki's audio program on Windows, and plays silence.
