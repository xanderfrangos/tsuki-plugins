// What is measured, how it becomes ten points a second, and the card that shows
// them. No threads and no Tsuki calls, so test_graphs.cpp can feed it fixed input.
#pragma once
#include <cmath>
#include <cwchar>
#include <deque>
#include <mutex>
#include "canvas.h"
#include "session_hooks.h"
#include "timestamp_stats.h"

struct Span { // the values within one tenth of a second
  int count = 0;
  double sum = 0;
  float low = 0, high = 0;
  void add(double v) {
    low = count ? std::min(low, float(v)) : float(v);
    high = count ? std::max(high, float(v)) : float(v);
    sum += v; ++count;
  }
};
struct Value { // one plotted point. Without has there is a hole in the line
  float mean = 0, low = 0, high = 0;
  bool has = false;
};
struct Point {
  Value network, wire, video, latency, jitter, lost, dropped, decoding, queue, audio, gaps, lateness, buffer;
};

// Written by Tsuki's stream worker and the presenter, read by the painter.
class Feed {
public:
  void start() { std::lock_guard<std::mutex> hold(lock); fresh(); streaming = true; }
  void stop() { std::lock_guard<std::mutex> hold(lock); fresh(); streaming = false; }
  void arrival(const M7ArrivalV1 &a) {
    std::lock_guard<std::mutex> hold(lock);
    assembled(a.assembled_us);
    videoBytes += a.bytes;
    latency.add(a.rtt_ms); jitter.add(a.variance_ms);
  }
  void decode(const M7DecodedV1 &d) {
    std::lock_guard<std::mutex> hold(lock);
    if (d.submitted_us && d.output_us >= d.submitted_us) decoding.add((d.output_us - d.submitted_us) / 1000.0);
  }
  void counters(const M7CountersV1 &c) {
    std::lock_guard<std::mutex> hold(lock);
    if (!counted) last = c;
    now = c; counted = true;
    queue.add(double(c.queue_depth));
  }
  void clock(const M7AudioClockV1 &c) {
    std::lock_guard<std::mutex> hold(lock);
    if (!c.rate || !c.time_us) return;
    if (!heard || c.discontinuity != first.discontinuity || c.rate != first.rate || c.position < first.position) {
      if (heard) ++gaps;
      first = c; heard = true;
    }
    audio.add((c.position - first.position) * 1000.0 / c.rate - (double(c.time_us) - double(first.time_us)) / 1000.0);
  }
  void gap() { std::lock_guard<std::mutex> hold(lock); lastAssembled = 0; } // some frames were not reported
  // From the presenter. Outside a stream (Tsuki's demo clip) its frames are all there is.
  void shown(const M7FrameMeta &m, const TimestampStats *stats) {
    std::lock_guard<std::mutex> hold(lock);
    if (!streaming && !m7_generated(&m) && m.tags[0] != lastShown) { lastShown = m.tags[0]; assembled(m.reassembled_us); }
    if (stats && stats->active && stats->frames != lastPaced) {
      lastPaced = stats->frames;
      lateness.add(stats->lateness_us / 1000.0);
      buffer.add(stats->buffer_us / 1000.0);
    }
  }

  Point take(double seconds) { // the time since the last call
    std::lock_guard<std::mutex> hold(lock);
    Point p;
    p.network = value(network); p.latency = value(latency); p.jitter = value(jitter); p.decoding = value(decoding);
    p.queue = value(queue); p.audio = value(audio); p.lateness = value(lateness); p.buffer = value(buffer);
    if (counted && seconds > 0) {
      const uint64_t video = videoBytes - lastVideoBytes, drops = now.queue_drops + now.skipped + now.decode_errors, had = last.queue_drops + last.skipped + last.decode_errors;
      p.wire = one(float(since(now.wire_bytes, last.wire_bytes) * 8 / seconds / 1e6));
      p.video = one(float(video * 8 / seconds / 1e6));
      p.lost = one(float(since(now.frames_lost, last.frames_lost)));
      p.dropped = one(float(since(drops, had)));
      last = now; lastVideoBytes = videoBytes;
    }
    if (heard) p.gaps = one(float(gaps));
    gaps = 0;
    network = latency = jitter = decoding = queue = audio = lateness = buffer = Span();
    return p;
  }

private:
  std::mutex lock;
  bool streaming = false, counted = false, heard = false;
  Span network, latency, jitter, decoding, queue, audio, lateness, buffer;
  uint64_t lastAssembled = 0, videoBytes = 0, lastVideoBytes = 0;
  uint32_t lastShown = 0, lastPaced = 0;
  int gaps = 0;
  M7CountersV1 now{}, last{};
  M7AudioClockV1 first{};

  void fresh() {
    network = latency = jitter = decoding = queue = audio = Span();
    counted = heard = false; lastAssembled = videoBytes = lastVideoBytes = 0; gaps = 0;
  }
  void assembled(uint64_t at) {
    if (at && lastAssembled && at > lastAssembled) network.add((at - lastAssembled) / 1000.0);
    if (at) lastAssembled = at;
  }
  static uint64_t since(uint64_t a, uint64_t b) { return a > b ? a - b : 0; }
  static Value value(const Span &s) { Value v; if (s.count) { v.mean = float(s.sum / s.count); v.low = s.low; v.high = s.high; v.has = true; } return v; }
  static Value one(float f) { Value v; v.mean = v.low = v.high = f; v.has = true; return v; }
};

struct Graph {
  const char *key;         // its setting
  const wchar_t *title, *unit;
  int decimals;
  float least;             // the scale never shrinks below this
  Value Point::*main, Point::*second;
  const wchar_t *secondName;
  enum Kind { Line, FrameTime, Bars, Signed } kind;
};
static const Graph GRAPHS[] = {
  {"network", L"Network frame time", L" ms", 1, 20, &Point::network, nullptr, nullptr, Graph::FrameTime},
  {"bandwidth", L"Bandwidth", L" Mbps", 1, 5, &Point::wire, &Point::video, L"video", Graph::Line},
  {"latency", L"Network latency", L" ms", 0, 10, &Point::latency, &Point::jitter, L"jitter", Graph::Line},
  {"drops", L"Frames lost", L"", 0, 4, &Point::lost, &Point::dropped, L"dropped here", Graph::Bars},
  {"decoding", L"Decoding time", L" ms", 1, 5, &Point::decoding, nullptr, nullptr, Graph::Line},
  {"queue", L"Decode queue", L"", 0, 3, &Point::queue, nullptr, nullptr, Graph::Line},
  {"audio", L"Audio clock drift", L" ms", 1, 5, &Point::audio, &Point::gaps, L"gaps", Graph::Signed},
  {"timestamp", L"Timestamp lateness", L" ms", 1, 5, &Point::lateness, &Point::buffer, L"buffer", Graph::Line},
};
constexpr int GRAPH_COUNT = int(sizeof(GRAPHS) / sizeof(*GRAPHS));

struct Look {
  uint32_t visible = 0; // bit n shows GRAPHS[n]
  float opacity = 0.75f;
  int points = 100;     // length of the history, ten per second
};

inline std::wstring number(float v, int decimals, bool sign = false) {
  wchar_t s[32];
  std::swprintf(s, 32, sign ? L"%+.*f" : L"%.*f", decimals, double(v));
  return s;
}
inline float roundUp(float v) { // to a round number
  const float power = std::pow(10.0f, std::floor(std::log10(v)));
  for (float step : {1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 5.0f, 7.5f}) if (v <= step * power * 1.0001f) return step * power;
  return 10 * power;
}

// Both sizes are in pixels. The card is one column, or two if that is too tall.
inline std::unique_ptr<Canvas> paint(const std::deque<Point> &points, const Look &look, float scale, int maxWidth, int maxHeight) {
  constexpr float PAD = 14, WIDTH = 300, PLOT = 40, HEAD = 22, GAP = 10, BETWEEN = 16;
  constexpr Colour SURFACE = 0xff101114, INK = 0xffefefef, QUIET = 0xff9c9c9c, GRID = 0x30ffffff, FIRST = 0xff3987e5, SECOND = 0xffd95926;
  std::vector<const Graph *> shown;
  for (int i = 0; i < GRAPH_COUNT; ++i) if (look.visible & (1u << i)) shown.push_back(&GRAPHS[i]);
  if (shown.empty() || maxWidth < 1 || maxHeight < 1) return nullptr;
  const int n = int(shown.size());
  auto tall = [&](int rows) { return PAD * 2 + rows * (HEAD + PLOT + GAP) - GAP; };
  int columns = tall(n) * scale > maxHeight && n > 1 ? 2 : 1;
  const int rows = (n + columns - 1) / columns;
  const float w = PAD * 2 + columns * WIDTH + (columns - 1) * BETWEEN, h = tall(rows);
  scale = std::min({scale, maxWidth / w, maxHeight / h});
  std::unique_ptr<Canvas> c(new Canvas(std::max(1, int(std::ceil(w * scale))), std::max(1, int(std::ceil(h * scale))), scale));
  c->box(0, 0, w, h, 8, fade(SURFACE, look.opacity));

  for (int i = 0; i < n; ++i) {
    const Graph &g = *shown[i];
    const float x = PAD + (i / rows) * (WIDTH + BETWEEN), top = PAD + (i % rows) * (HEAD + PLOT + GAP), y = top + HEAD, bottom = y + PLOT;
    float most = g.least;
    Value now, nowSecond;
    float total = 0, totalSecond = 0;
    const size_t from = points.size() > size_t(look.points) ? points.size() - look.points : 0;
    for (size_t k = from; k < points.size(); ++k) {
      const Value &v = points[k].*g.main;
      const Value s = g.second ? points[k].*g.second : Value();
      if (v.has) { now = v; total += v.mean; most = std::max({most, std::fabs(v.high), std::fabs(v.low)}); }
      if (s.has) { nowSecond = s; totalSecond += s.mean; if (g.kind != Graph::Signed) most = std::max(most, g.kind == Graph::Bars ? v.high + s.high : s.high); }
    }
    most = roundUp(most);
    const bool counts = g.kind == Graph::Bars;

    // Title, then the second line's name and value next to its colour, then the value
    float after = x + c->text(x, top, g.title, 15, false, INK) + 10;
    if (g.second && nowSecond.has) {
      const float amount = g.kind == Graph::Signed || counts ? totalSecond : nowSecond.mean;
      c->box(after, top + 8, 9, 3, 1.5f, SECOND);
      c->text(after + 13, top + 2, std::wstring(g.secondName) + L" " + number(amount, g.kind == Graph::Signed ? 0 : g.decimals), 12, false, QUIET);
    }
    if (!now.has) c->text(x + WIDTH, top, L"no data", 14, false, QUIET, Canvas::Right);
    else {
      std::wstring value = number(counts ? total : now.mean, g.decimals, g.kind == Graph::Signed) + g.unit;
      if (g.kind == Graph::FrameTime && now.mean > 0) value += L"  " + number(1000 / now.mean, 0) + L" FPS";
      c->text(x + WIDTH, top - 1, value, 15, true, INK, Canvas::Right);
    }

    // Two quiet lines: the end of the scale and zero
    const float zero = g.kind == Graph::Signed ? y + PLOT / 2 : bottom, reach = g.kind == Graph::Signed ? PLOT / 2 : PLOT;
    c->line(x, y, x + WIDTH, y, 1, GRID);
    c->line(x, zero, x + WIDTH, zero, 1, GRID);
    const float step = WIDTH / std::max(1, look.points - 1);
    auto across = [&](size_t k) { return x + WIDTH - step * float(points.size() - 1 - k); };
    auto up = [&](float v) { return zero - v / most * reach; };
    if (counts || g.kind == Graph::Signed) { // bars for things that are counted
      const float room = std::max(1.0f, step - 1);
      for (size_t k = from; k < points.size(); ++k) {
        const Value a = counts ? points[k].*g.main : Value(), b = points[k].*g.second;
        if (a.mean > 0) c->box(across(k) - room, up(a.mean), room, bottom - up(a.mean), 0, FIRST);
        if (b.mean > 0 && counts) c->box(across(k) - room, up(a.mean + b.mean), room, up(a.mean) - up(a.mean + b.mean), 0, SECOND);
        if (b.mean > 0 && !counts) c->box(across(k) - room, y, room, PLOT, 0, SECOND);
      }
    }
    if (!counts) {
      auto draw = [&](Value Point::*field, Colour colour, bool band) {
        std::vector<Gdiplus::PointF> line, low;
        auto finish = [&] {
          if (band && line.size() > 1) { // how far single frames strayed within each tenth of a second
            std::vector<Gdiplus::PointF> shape;
            size_t k = 0;
            for (auto &p : line) { shape.push_back({p.X, low[k].X}); ++k; }
            for (k = line.size(); k--;) shape.push_back({line[k].X, low[k].Y});
            c->area(shape, fade(colour, 0.35f));
          }
          c->lines(line, 2, colour);
          line.clear(); low.clear();
        };
        for (size_t k = from; k < points.size(); ++k) {
          const Value &v = points[k].*field;
          if (!v.has) { finish(); continue; }
          line.push_back({across(k), up(v.mean)});
          low.push_back({up(v.high), up(v.low)}); // X holds the top edge
        }
        finish();
      };
      if (g.second && g.kind != Graph::Signed) draw(g.second, SECOND, false);
      draw(g.main, FIRST, true);
    }
    const std::wstring end = number(most, most == std::floor(most) ? 0 : 1) + g.unit;
    c->box(x, y + 1, c->textWidth(end, 11, false) + 6, 14, 3, fade(SURFACE, 0.8f)); // keeps it readable over a line
    c->text(x + 2, y + 1, end, 11, false, QUIET);
  }
  return c;
}
