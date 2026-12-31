// Sound output with the fork's adjustable buffer and fades. Tsuki decodes the
// stream in a separate worker process and hands over 16-bit samples here.
// Nothing may be written to stdout, which that worker uses to talk to Tsuki.
//
// Built with TSUKI_REPLACES, it takes the place of Tsuki's own sound output on Linux.
// It then goes by that ID, and the Gamepad UI keeps the settings, see file_settings.h.
#define SDL_MAIN_HANDLED
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <time.h>
#endif
#ifdef TSUKI_REPLACES
#include "file_settings.h"
#endif
#include <SDL.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include "provider_extensions.h"
#include "audio_stats.h"
#include "buffer.h"
#include "sandbox.h"

namespace {
#ifdef TSUKI_REPLACES
constexpr const char *Id = "core.opus-sdl";
#else
constexpr const char *Id = "core.audio-output.xanderfrangos.buffer";
#endif
#ifdef _WIN32
constexpr bool Windows = true;
constexpr const char *Backends[][2] = {{"WASAPI", "wasapi"}, {"DirectSound", "directsound"}, {"WinMM", "winmm"}};
uint64_t nowUs() { // the clock Tsuki compares audio reports with
  LARGE_INTEGER t, hz;
  QueryPerformanceCounter(&t);
  QueryPerformanceFrequency(&hz);
  return uint64_t(t.QuadPart / hz.QuadPart) * 1000000 + uint64_t(t.QuadPart % hz.QuadPart) * 1000000 / hz.QuadPart;
}
#else
constexpr bool Windows = false;
constexpr const char *Backends[][2] = {{"PipeWire", "pipewire"}, {"PulseAudio", "pulseaudio"}, {"ALSA", "alsa"}};
uint64_t nowUs() {
  timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return uint64_t(t.tv_sec) * 1000000 + uint64_t(t.tv_nsec) / 1000;
}
#endif

class Output {
public:
  bool open(const StreamingOpenV1 &info) {
    channels = int(info.channels); rate = int(info.rate);
    if (channels < 1 || channels > 8 || rate < 8000) {
      std::fprintf(stderr, "[audio buffer] can't play %d channels at %d Hz\n", channels, rate);
      return false;
    }
#ifdef TSUKI_REPLACES
    const FileSettings file("core.audio-output.xanderfrangos.buffer");
    const StreamingSettingV1 *settings = file.get();
#else
    const StreamingSettingV1 *settings = info.settings;
#endif
#ifndef _WIN32
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_APP_NAME, "Tsuki"); // in the volume settings, as Tsuki does
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_STREAM_NAME, "Tsuki");
#endif
    const char *ms = streaming_setting(settings, "buffer"), *backend = streaming_setting(settings, "backend");
    bufferMs = ms ? std::atoi(ms) : 0; // "Automatic" is 0
    for (const auto &b : Backends) if (backend && !std::strcmp(backend, b[0])) driver = b[1];
    if (SDL_AudioInit(*driver ? driver : nullptr)) {
      std::fprintf(stderr, "[audio buffer] could not start %s: %s\n", *driver ? driver : "audio", SDL_GetError());
      if (!*driver || SDL_AudioInit(nullptr)) return false;
    }
    started = true;
    buffer.reset(new AudioBuffer(channels, rate, bufferMs));
    numbers.open(AudioStatsMap::parent(), true); // for the graphs. Sound works without it
    if (!openDevice()) return false;
    std::fprintf(stderr, "[audio buffer] %s, %d channels at %d Hz, %d samples per request, buffer %s %d ms\n", SDL_GetCurrentAudioDriver(),
                 channels, rate, period, bufferMs ? "fixed at" : "automatic, starting at", buffer->targetMs.load());
    return true;
  }
  ~Output() {
    if (device) SDL_CloseAudioDevice(device); // waits for a running request
    if (buffer) log(true);
    if (started) SDL_AudioQuit();
  }
  void clear() { buffer->clear(); }
  int32_t play(const int16_t *pcm, uint32_t count) {
    // An unplugged device stays dead. Open the new default one instead.
    if (!device || SDL_GetAudioDeviceStatus(device) == SDL_AUDIO_STOPPED) {
      const uint64_t now = nowUs();
      if (now - triedUs < 1000000) return 1;
      triedUs = now;
      if (device) SDL_CloseAudioDevice(device);
      device = 0;
      if (!openDevice()) return 1;
      std::fprintf(stderr, "[audio buffer] switched to the new sound device\n");
    }
    const bool taken = buffer->push(pcm, int(count));
    if ((sinceLog += count) >= uint32_t(rate)) { sinceLog = 0; log(false); }
    return taken ? 0 : 1;
  }
  int32_t clock(StreamingAudioClockV1 *out) {
    std::lock_guard<std::mutex> hold(clockLock);
    if (!shown.time_us) return 0;
    *out = shown;
    return 1;
  }
  // For the graphs in Tsuki's sandbox, where they can't read our shared memory
  int32_t metrics(StreamingAudioMetricsV1 *out) {
    std::lock_guard<std::mutex> hold(clockLock);
    if (!measured.sequence) return 0;
    *out = measured;
    return 1;
  }

private:
  bool openDevice() {
    SDL_AudioSpec want{}, have{};
    want.freq = rate; want.format = AUDIO_F32SYS; want.channels = Uint8(channels);
    // Tsuki's sandbox keeps one request of sound ready, and on Windows can take over 15 ms
    // to ask for the next one. With 10 ms requests, that leaves gaps many times a second.
    want.samples = Uint16(Windows && sandboxed() ? rate / 50 : std::max(480, rate / 100));
    want.callback = [](void *me, Uint8 *out, int bytes) { static_cast<Output *>(me)->request(reinterpret_cast<float *>(out), bytes); };
    want.userdata = this;
    device = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (!device) { std::fprintf(stderr, "[audio buffer] could not open a sound device: %s\n", SDL_GetError()); return false; }
    period = have.samples;
    SDL_PauseAudioDevice(device, 0);
    return true;
  }
  void request(float *out, int bytes) {
    const int count = bytes / int(sizeof(float) * channels);
    const int played = buffer->render(out, count);
    const uint64_t now = nowUs(), sinceUs = requestedUs ? now - requestedUs : 0;
    const int waiting = buffer->queuedFrames();
    requestedUs = now;
    if (AudioStats *n = numbers.stats) {
      n->target_ms = uint32_t(buffer->targetMs); n->underruns = uint32_t(buffer->underruns); n->refused = uint32_t(buffer->refused);
      n->add({float(sinceUs) / 1000, count * 1000.0f / rate, waiting * 1000.0f / rate});
    }
    const int dropped = buffer->dropped;
    const auto us = [&](int frames) { return uint32_t(std::max<int64_t>(0, int64_t(frames) * 1000000 / rate)); };
    std::lock_guard<std::mutex> hold(clockLock);
    measured = {measured.sequence + 1, us(waiting), uint32_t(buffer->targetMs) * 1000, uint32_t(std::min<uint64_t>(sinceUs, 10000000)), us(count), uint32_t(buffer->underruns), uint32_t(buffer->refused)};
    if (!measured.sequence) measured.sequence = 1; // 0 is for none
    // Position counts the stream's samples, so a gap or a drop is a new start.
    if ((played < count && wasPlaying) || dropped != lastDropped) ++shown.discontinuity;
    position += uint64_t(played) + uint64_t(dropped - lastDropped);
    lastDropped = dropped;
    wasPlaying = played == count;
    shown.position = position; shown.time_us = nowUs(); shown.rate = uint32_t(rate);
  }
  void log(bool last) {
    const int now[4] = {buffer->targetMs, buffer->underruns, buffer->dropped * 1000 / rate, buffer->refused};
    if (!last && !std::memcmp(now, logged, sizeof(now))) return;
    std::memcpy(logged, now, sizeof(now));
    std::fprintf(stderr, "[audio buffer] %s%d ms target, %d gaps, %d ms skipped to catch up, %d packets refused\n",
                 last ? "in total: " : "", now[0], now[1], now[2], now[3]);
  }

  int channels = 0, rate = 0, bufferMs = 0, period = 0;
  const char *driver = "";
  bool started = false;
  std::unique_ptr<AudioBuffer> buffer;
  SDL_AudioDeviceID device = 0;
  uint64_t triedUs = 0;
  uint32_t sinceLog = 0;
  int logged[4] = {-1, 0, 0, 0};
  std::mutex clockLock;
  StreamingAudioClockV1 shown{};
  StreamingAudioMetricsV1 measured{};
  uint64_t position = 0;
  int lastDropped = 0;
  AudioStatsMap numbers;
  uint64_t requestedUs = 0;
  bool wasPlaying = false;
};

void *open(const StreamingOpenV1 *info) {
  try {
    std::unique_ptr<Output> o(new Output);
    if (o->open(*info)) return o.release();
  } catch (...) {}
  return nullptr;
}
}

extern "C" STREAMING_MEDIA_EXPORT const StreamingMediaV1 *streaming_get_media_v1() {
  static const StreamingAudioOutputMetricsV2 table = [] {
    StreamingAudioOutputMetricsV2 t{};
    StreamingMediaV1 &base = t.output.output.base;
    base.version = STREAMING_MEDIA_ABI; base.size = sizeof(t);
    base.id = Id; base.contract = "audio-output/1";
    base.capabilities = STREAMING_ROLE_V2 | STREAMING_AUDIO_METRICS;
    base.open = open;
    base.close = [](void *p) { delete static_cast<Output *>(p); };
    base.reset = [](void *p) { static_cast<Output *>(p)->clear(); };
    base.audio = [](void *p, const int16_t *pcm, uint32_t frames) -> int32_t { return static_cast<Output *>(p)->play(pcm, frames); };
    t.metrics = [](void *p, StreamingAudioMetricsV1 *out) -> int32_t { return static_cast<Output *>(p)->metrics(out); };
    t.output.output.clock = [](void *p, uint64_t, StreamingAudioClockV1 *out) -> int32_t { return static_cast<Output *>(p)->clock(out); };
    return t;
  }();
  return &table.output.output.base;
}
