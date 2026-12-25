// Plays a tone through the buffer with a pretend network and sound card, and
// looks at what comes out: clicks, gaps, and how late the sound is. The same
// arrivals also go through a copy of Tsuki's rules (20 ms to start, nothing
// taken past 60 ms) to compare.
#include <cstdio>
#include <functional>
#include "../buffer.h"

constexpr int Rate = 48000, Channels = 2, Packet = 240, Request = 480; // 5 ms and 10 ms
constexpr double Step = 2 * 3.14159265358979 * 440 / Rate;
static int failed;

struct Result { int clicks = 0, gaps = 0; double silentMs = 0, delayMs = 0; int targetMs = 0; };
struct Tsuki { // SdlOutput in Tsuki's client/src/local_audio.rs
  std::vector<float> queue;
  size_t head = 0;
  bool running = false;
  size_t frames() const { return (queue.size() - head) / Channels; }
  bool push(const int16_t *pcm, int n) {
    if (frames() && frames() + n > Rate * 60 / 1000) return false;
    for (int i = 0; i < n * Channels; ++i) queue.push_back(pcm[i] / 32768.f);
    if (frames() >= Rate * 20 / 1000) running = true;
    return true;
  }
  void render(float *out, int n) {
    for (int i = 0; i < n * Channels; ++i) out[i] = running && head < queue.size() ? queue[head++] : 0;
  }
};

// arrival(i) is when packet i arrives, in ms. rateError is how much faster the
// host's sound clock runs than the card's.
static Result play(double seconds, int bufferMs, bool tsuki, const std::function<double(int)> &arrival, double mutedAt = -1) {
  AudioBuffer ours(Channels, Rate, bufferMs);
  Tsuki theirs;
  Result r;
  int packet = 0;
  double before = 0, beforeThat = 0, delay = 0;
  long delays = 0;
  int quiet = 0;
  bool heard = false;
  std::vector<float> out(Request * Channels);
  for (int tick = 0; tick * 10. < seconds * 1000; ++tick) {
    const double now = tick * 10.;
    for (; arrival(packet) <= now; ++packet) {
      if (mutedAt >= 0 && arrival(packet) >= mutedAt) continue;
      int16_t pcm[Packet * Channels];
      for (int i = 0; i < Packet; ++i)
        pcm[i * 2] = pcm[i * 2 + 1] = int16_t(16000 * std::sin(Step * (double(packet) * Packet + i)));
      tsuki ? theirs.push(pcm, Packet) : ours.push(pcm, Packet);
    }
    if (mutedAt >= 0 && now >= mutedAt && now < mutedAt + 10) ours.clear();
    if (tsuki) theirs.render(out.data(), Request); else ours.render(out.data(), Request);
    delay += tsuki ? theirs.frames() : ours.queuedFrames();
    ++delays;
    for (int i = 0; i < Request; ++i) {
      const double v = out[i * 2];
      // A steady tone bends by less than 0.0017 per sample. A fade adds a little, a click a lot.
      if (std::fabs(v - 2 * before + beforeThat) > .006) ++r.clicks;
      beforeThat = before; before = v;
      if (v == 0) ++quiet;
      else { if (quiet > 24 && heard) { ++r.gaps; r.silentMs += quiet * 1000. / Rate; } quiet = 0; heard = true; }
    }
  }
  r.delayMs = delay / delays * 1000 / Rate;
  r.targetMs = ours.targetMs;
  return r;
}
static void show(const char *what, const Result &t, const Result &o) {
  std::printf("%-44s Tsuki %3d clicks %3d gaps %6.0f ms silent %5.1f ms queued | buffer %3d clicks %3d gaps %6.0f ms silent %5.1f ms queued, target %d ms\n",
              what, t.clicks, t.gaps, t.silentMs, t.delayMs, o.clicks, o.gaps, o.silentMs, o.delayMs, o.targetMs);
}
static void expect(bool ok, const char *what) { if (!ok) { std::printf("  FAILED: %s\n", what); failed = 1; } }

int main() {
  const auto steady = [](int i) { return i * 5.; };
  const auto random = [](int i, unsigned salt) { unsigned v = unsigned(i) * 2654435761u + salt; v ^= v >> 15; v *= 2246822519u; v ^= v >> 13; return (v & 65535) / 65536.; };
  { const Result t = play(30, 0, true, steady), o = play(30, 0, false, steady);
    show("Steady", t, o); expect(!o.clicks && !o.gaps && o.targetMs == 20, "steady sound is untouched"); }
  { const Result o = play(130, 0, false, steady);
    show("Steady for two minutes", {}, o); expect(!o.clicks && !o.gaps && o.targetMs == 10, "the target shrinks by 5 ms a minute"); }
  { // Packets keep their order, so one late packet holds up the ones behind it.
    std::vector<double> at; double last = 0;
    for (int i = 0; i < 14000; ++i) at.push_back(last = std::max(last, i * 5. + 25 * std::pow(random(i, 1), 4)));
    const auto wifi = [&](int i) { return at[i]; };
    const Result t = play(60, 0, true, wifi), o = play(60, 0, false, wifi);
    show("Up to 25 ms late", t, o); expect(!o.clicks, "no clicks"); expect(o.gaps <= 3, "few gaps"); }
  { const auto stall = [](int i) { const double t = i * 5., in = std::fmod(t, 3000); return in < 45 ? t - in + 45 : t; };
    const Result t = play(60, 0, true, stall), o = play(60, 0, false, stall), f = play(60, 60, false, stall);
    show("45 ms stall every 3 seconds", t, o); show("  the same, fixed at 60 ms", t, f);
    expect(!o.clicks && !f.clicks, "no clicks"); expect(o.gaps <= 4, "gaps stop once the target has grown"); expect(!f.gaps, "a 60 ms buffer covers a 45 ms stall"); expect(o.targetMs > 20, "the target grew"); }
  { const auto burst = [](int i) { const double t = i * 5.; return t > 2000 && t < 2150 ? 2150 : t; };
    const Result t = play(20, 0, true, burst), o = play(20, 0, false, burst);
    show("150 ms arriving at once", t, o); expect(!o.clicks, "no clicks"); expect(o.gaps == 1, "one gap"); expect(o.delayMs < 60, "delay comes back down"); }
  { const auto fast = [](int i) { return i * 5. * .998; };
    const Result t = play(60, 0, true, fast), o = play(60, 0, false, fast);
    show("Host's sound clock 0.2% fast", t, o); expect(!o.clicks && !o.gaps, "nothing audible"); expect(o.delayMs < 55, "delay stays bounded"); }
  { const auto pause = [](int i) { return i < 400 ? i * 5. : i * 5. + 5000; };
    const Result t = play(20, 0, true, pause), o = play(20, 0, false, pause);
    show("Stream paused for 5 seconds", t, o); expect(!o.clicks && o.targetMs == 20, "a pause does not grow the target"); }
  { const Result o = play(10, 0, false, steady, 5000);
    show("Muted", {}, o); expect(!o.clicks, "muting fades out"); }
  std::printf(failed ? "Some checks failed\n" : "All checks passed\n");
  return failed;
}
