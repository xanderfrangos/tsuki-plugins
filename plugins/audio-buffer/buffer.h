#pragma once
// The jitter buffer from the fork's SDL audio renderer (sdlaud.cpp), for sound
// that Tsuki has already decoded. The rules and numbers are the fork's:
//   - playback starts once the target amount is buffered, and fades in
//   - when sound runs out, the last of it fades out instead of cutting off
//   - when too much builds up, the excess is taken out under a crossfade
//   - an automatic target grows after a gap and shrinks after a quiet minute
// The fork also has Opus stretch the sound over a late packet. Tsuki keeps the
// decoder, so here a late packet that empties the buffer is always a short fade.
//
// push() and clear() run on Tsuki's thread, render() on the sound device's.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <vector>

class AudioBuffer {
public:
  static constexpr int FadeMs = 2, InitialMs = 20, MinimumMs = 10, MaximumMs = 80;
  static constexpr int GrowMs = 10, ShrinkMs = 5, ShrinkAfterSeconds = 60;
  static constexpr int PauseMs = 500; // a longer gap is the stream pausing, not jitter
  static constexpr int CapacityMs = 400;

  AudioBuffer(int channels, int rate, int bufferMs)
      : channels(channels), rate(rate), automatic(bufferMs <= 0), target(frames(automatic ? InitialMs : bufferMs)),
        fade(frames(FadeMs)), ring(size_t(frames(CapacityMs)) * channels) {
    targetMs = automatic ? InitialMs : bufferMs;
  }

  // Returns false if the device has stopped taking sound and there is no room.
  bool push(const int16_t *pcm, int count) {
    std::lock_guard<std::mutex> hold(lock);
    if (count <= 0) return true;
    if (count > capacity() - queued) { ++refused; return false; }
    packet = count;
    for (int i = 0; i < count; ++i) {
      float *to = at(queued + i);
      for (int c = 0; c < channels; ++c) to[c] = pcm[i * channels + c] / 32768.f;
    }
    queued += count;
    return true;
  }
  // The stream was muted. What is left fades out.
  void clear() {
    std::lock_guard<std::mutex> hold(lock);
    stopping = true;
  }

  // Fills out and returns how many frames of the stream are in it.
  int render(float *out, int count) {
    std::lock_guard<std::mutex> hold(lock);
    if (stopping) {
      stopping = false;
      const int played = playing ? runOut(out, count) : 0;
      if (!played) std::memset(out, 0, size_t(count) * channels * sizeof(float));
      queued = 0;
      playing = starved = false;
      return played;
    }
    if (!playing) {
      // Silent until the target and this request are both there
      if (queued < target + count) {
        std::memset(out, 0, size_t(count) * channels * sizeof(float));
        if (starved) starvedFrames = std::min(starvedFrames + count, frames(PauseMs));
        return 0;
      }
      if (starved && starvedFrames < frames(PauseMs)) {
        ++underruns;
        adjust(GrowMs);
      }
      starved = false;
      playing = true;
      fadeIn = fade;
    }
    // Keep a fade's worth past this request, so that there is always something
    // left to fade out if nothing else arrives.
    if (queued < count + fade) {
      const int played = runOut(out, count);
      playing = false;
      starved = true;
      starvedFrames = count - played;
      calmFrames = 0;
      return played;
    }
    // A burst after a delay, or a sound card slower than the host
    if (queued - count > 2 * target + packet) dropTo(count, target);

    for (int i = 0; i < count; ++i) std::memcpy(out + size_t(i) * channels, at(i), channels * sizeof(float));
    applyFadeIn(out, count);
    take(count);
    calmFrames += count;
    if (calmFrames >= uint64_t(rate) * ShrinkAfterSeconds) adjust(-ShrinkMs);
    return count;
  }

  int queuedFrames() { std::lock_guard<std::mutex> hold(lock); return queued; }
  std::atomic<int> targetMs{0}, underruns{0}, dropped{0}, refused{0}; // dropped counts frames

private:
  int frames(int ms) const { return int(int64_t(ms) * rate / 1000); }
  int capacity() const { return int(ring.size()) / channels; }
  float *at(int frame) { return &ring[size_t((head + frame) % capacity()) * channels]; }
  void take(int count) { head = (head + count) % capacity(); queued -= count; }
  static float rising(int i, int length) { return .5f - .5f * std::cos(3.14159265f * (i + .5f) / length); }

  void applyFadeIn(float *out, int count) {
    const int n = std::min(count, fadeIn), start = fade - fadeIn;
    for (int i = 0; i < n; ++i) for (int c = 0; c < channels; ++c) out[i * channels + c] *= rising(start + i, fade);
    fadeIn -= n;
  }
  // Plays what is left, fades its end and fills up with silence.
  int runOut(float *out, int count) {
    const int n = std::min(queued, count);
    for (int i = 0; i < n; ++i) std::memcpy(out + size_t(i) * channels, at(i), channels * sizeof(float));
    applyFadeIn(out, n);
    const int f = std::min(fade, n);
    for (int i = 0; i < f; ++i) for (int c = 0; c < channels; ++c) out[size_t(n - f + i) * channels + c] *= 1 - rising(i, f);
    std::memset(out + size_t(n) * channels, 0, size_t(count - n) * channels * sizeof(float));
    queued = 0;
    return n;
  }
  // Takes frames out after the next `keep`, down to `left` behind them. The end
  // of what goes is blended into the end of what stays, so the join is smooth.
  void dropTo(int keep, int left) {
    const int gone = queued - keep - left, f = std::min({fade, keep, gone});
    if (gone <= 0) return;
    for (int i = 0; i < f; ++i) {
      float *stay = at(keep - f + i);
      const float *next = at(keep + gone - f + i), w = rising(i, f);
      for (int c = 0; c < channels; ++c) stay[c] = stay[c] * (1 - w) + next[c] * w;
    }
    // Move the kept part up against the rest. It is the shorter of the two.
    for (int i = keep - 1; i >= 0; --i) std::memcpy(at(i + gone), at(i), channels * sizeof(float));
    take(gone);
    dropped += gone;
  }
  void adjust(int ms) {
    calmFrames = 0;
    if (!automatic) return;
    targetMs = std::clamp(targetMs + ms, MinimumMs, MaximumMs);
    target = frames(targetMs);
  }

  const int channels, rate;
  const bool automatic;
  int target;
  const int fade;
  std::vector<float> ring;
  int head = 0, queued = 0, packet = 0;
  bool playing = false, starved = false, stopping = false;
  int starvedFrames = 0, fadeIn = 0;
  uint64_t calmFrames = 0;
  std::mutex lock;
};
