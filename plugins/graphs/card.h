// The card with the graphs, after the fork's paintStatsGraphs in overlaypainter.cpp.
#pragma once
#include <cwchar>
#include "canvas.h"
#include "measure.h"

struct GraphSpec {
  GraphId id;
  const char *key; // its setting
  const wchar_t *name, *unit;
  int decimals;
  float least;     // the scale never shrinks below this, so noise doesn't look like trouble
  Colour colour;
  enum { Spread = 1, FrameRate = 2, Symmetric = 4, SumSecond = 8 };
  int flags;       // Spread: shows how far single frames strayed. SumSecond: a count, only in the label
  const wchar_t *secondName;
  Colour secondColour;
};
// In the order they are dealt into two columns. IDs are the bits of Look::visible.
// Named after Tsuki's stats where those have the same number. The settings' keys
// keep their first names, so saved choices stay.
static const GraphSpec GRAPHS[] = {
  {IncomingFrametime, "incoming_frametime", L"Incoming frametime", L" ms", 1, 20, 0xff26a69a, GraphSpec::Spread | GraphSpec::FrameRate, nullptr, 0},
  {RenderingFrametime, "rendering_frametime", L"Rendering frametime", L" ms", 1, 20, 0xff4caf50, GraphSpec::Spread | GraphSpec::FrameRate, nullptr, 0},
  {Bandwidth, "bandwidth", L"Bandwidth", L" Mbps", 1, 5, 0xffec407a, 0, L"video", 0xfff8bbd0},
  {DecodingFrametime, "decoding_frametime", L"Decoding frametime", L" ms", 1, 20, 0xff5c6bc0, GraphSpec::Spread | GraphSpec::FrameRate, nullptr, 0},
  {HostLatency, "host_latency", L"Host processing latency", L" ms", 1, 10, 0xff42a5f5, GraphSpec::Spread, nullptr, 0},
  {NetworkLatency, "network_latency", L"Network latency", L" ms", 0, 20, 0xffab47bc, 0, nullptr, 0},
  {Reassembly, "reassembly", L"Frame reassembly", L" ms", 1, 5, 0xff26c6da, GraphSpec::Spread, nullptr, 0},
  {NetworkJitter, "network_jitter", L"Network latency variance", L" ms", 1, 5, 0xff7e57c2, 0, nullptr, 0},
  {QueueDepth, "queue_depth", L"Decoder queue depth", L"", 0, 3, 0xff9ccc65, 0, nullptr, 0},
  {FrameQueue, "frame_queue", L"Frame queue", L" ms", 1, 5, 0xff78909c, GraphSpec::Spread, nullptr, 0},
  {NetworkDrops, "network_drops", L"Dropped by network", L"", 0, 4, 0xffef5350, 0, nullptr, 0},
  {ClientDrops, "client_drops", L"Dropped by frame pacing", L"", 0, 4, 0xffffa726, 0, nullptr, 0},
  {DecodingTime, "decoding_time", L"Decoding time", L" ms", 1, 5, 0xff8d6e63, GraphSpec::Spread, nullptr, 0},
  {RenderingTime, "rendering_time", L"Rendering time", L" ms", 1, 10, 0xffd4e157, GraphSpec::Spread, nullptr, 0},
  {Lateness, "lateness", L"Lateness vs host timestamps", L" ms", 1, 5, 0xffffca28, GraphSpec::Spread, nullptr, 0},
  {CaptureToDisplay, "capture_to_display", L"Capture-to-Display", L" ms", 1, 20, 0xfff48fb1, GraphSpec::Spread, nullptr, 0},
  {PacingBuffer, "pacing_buffer", L"Pacing buffer vs lateness", L" ms", 1, 5, 0xffff8a65, GraphSpec::Spread, L"buffer", 0xffffccbc},
  {PresentedSmoothness, "presented_smoothness", L"Frametime variation", L" ms", 2, 2, 0xff66bb6a, GraphSpec::Spread, L"host", 0xffc8e6c9},
  {ScheduleError, "schedule_error", L"Pacing schedule error", L" ms", 2, 1, 0xffef9a9a, GraphSpec::Spread | GraphSpec::Symmetric, nullptr, 0},
  {SmoothingShift, "smoothing_shift", L"Smoothing shift", L" ms", 2, 2, 0xff4dd0e1, GraphSpec::Spread | GraphSpec::Symmetric | GraphSpec::SumSecond, L"re-anchors", 0xffb2ebf2},
  {VblankWait, "vblank_wait", L"V-blank wait", L" ms", 1, 10, 0xff9575cd, GraphSpec::Spread | GraphSpec::Symmetric, L"trim", 0xffd1c4e9},
  {ReleaseToPresent, "release_to_present", L"Release to present", L" ms", 2, 2, 0xffa1887f, GraphSpec::Spread, L"lead", 0xffd7ccc8},
  {IncomingSmoothness, "incoming_smoothness", L"Host pacing", L"%", 2, 100, 0xff80cbc4, 0, nullptr, 0},
  {VrrSmoothness, "vrr_smoothness", L"VRR smoothness", L"%", 2, 100, 0xffa5d6a7, 0, nullptr, 0},
  {AudioBuffer, "audio_buffer", L"Audio buffer", L" ms", 0, 20, 0xff29b6f6, GraphSpec::Spread, L"target", 0xffb3e5fc},
  {AudioTrouble, "audio_trouble", L"Audio underruns/gaps", L"", 0, 4, 0xffff7043, 0, L"underruns", 0xffffccbc},
  {AudioDevice, "audio_device", L"Audio device timing", L" ms", 1, 20, 0xffba68c8, GraphSpec::Spread, L"request", 0xffe1bee7},
};
static_assert(sizeof(GRAPHS) / sizeof(*GRAPHS) == GRAPH_COUNT, "one row per graph");
// Tsuki's name for the capture latency, which depends on what could be measured.
inline const wchar_t *graphName(const GraphSpec &g, CaptureEnd end) {
  if (g.id != CaptureToDisplay || end == CaptureEnd::Waiting) return g.name;
  return end == CaptureEnd::Submit ? L"Capture-to-Submit" : end == CaptureEnd::Render ? L"Capture-to-Render" : L"Capture-to-Present";
}

struct Look {
  uint32_t visible = 0; // bit n shows the graph with ID n
  bool chips = true;
  int plot = 40;        // height of each plot
  float opacity = 0.75f;
  int seconds = 10;
  bool operator==(const Look &o) const { return visible == o.visible && chips == o.chips && plot == o.plot && opacity == o.opacity && seconds == o.seconds; }
};
struct StreamInfo {
  int width = 0, height = 0, fps = 0;
  uint32_t format = 0; // Moonlight's VIDEO_FORMAT_*
  bool hdr = false, vsync = false, vrr = false, timestamp = false;
  const wchar_t *upscaler = nullptr;
};
struct Cost { // of the card itself, over the plotted time, in milliseconds
  std::deque<float> values;
  void add(float v, size_t limit) { values.push_back(v); while (values.size() > limit) values.pop_front(); }
};

inline std::wstring decimal(float v, int decimals) {
  wchar_t s[32];
  std::swprintf(s, 32, L"%.*f", decimals, double(v));
  return s;
}
inline std::vector<std::wstring> streamChips(const StreamInfo &i) {
  std::vector<std::wstring> c;
  if (i.width > 0 && i.height > 0) c.push_back(std::to_wstring(i.width) + L"\u00d7" + std::to_wstring(i.height));
  if (i.fps > 0) c.push_back(std::to_wstring(i.fps) + L" FPS");
  if (i.vrr) c.push_back(L"VRR Pacing"); else if (i.vsync) c.push_back(L"V-Sync");
  if (i.timestamp) c.push_back(L"Timestamp pacing");
  if (i.format) {
    c.push_back(i.format & 0x000f ? L"H.264" : i.format & 0x0f00 ? L"HEVC" : i.format & 0xf000 ? L"AV1" : i.format & 0xf0000 ? L"PyroWave" : L"Unknown codec");
    c.push_back(i.format & M7_FORMAT_TEN_BIT ? L"10-bit" : L"8-bit");
    c.push_back(i.hdr ? L"HDR" : L"SDR");
    c.push_back(i.format & M7_FORMAT_444 ? L"4:4:4" : L"4:2:0");
  }
#ifdef _WIN32
  c.push_back(L"D3D11");
#else
  c.push_back(L"OpenGL"); // what Tsuki draws with there, except for PyroWave
#endif
  if (i.upscaler) c.push_back(i.upscaler);
  return c;
}

class Card {
public:
  explicit Card(Ink &ink) : ink(ink), backdrop(ink) {}
  // Rounds up to 1, 2 or 5 times a power of ten
  static float niceCeil(float v) {
    if (!(v > 0)) return 1;
    const float power = std::pow(10.0f, std::floor(std::log10(v))), n = v / power;
    return (n <= 1 ? 1 : n <= 2 ? 2 : n <= 5 ? 5 : 10) * power;
  }

  // The most samples a full window holds is seconds * 10. False without anything to show.
  bool paint(Canvas &c, const std::deque<Point> &points, const Look &look, const StreamInfo &info, const Cost &painting, const Cost &uploading,
             float scale, int maxWidth, int maxHeight) {
    const Palette &p = ink.tv ? Tv : Desktop;
    std::vector<const GraphSpec *> columns[2];
    int count = 0;
    for (const GraphSpec &g : GRAPHS) if (look.visible & (1u << g.id)) columns[count++ % 2].push_back(&g);
    const std::vector<std::wstring> chips = look.chips ? streamChips(info) : std::vector<std::wstring>();
    if (!count && chips.empty()) return false;
    const int across = std::min(count, 2), down = (count + 1) / 2;

    const Type header{15, 600, 1.2f}, label{15}, value{16, 600}, small{13}, chip{14, 600};
    constexpr float Pad = 14, Column = 304, Between = 16, Label = 21, LabelGap = 3, Gap = 10, Margin = 14, ChipPad = 8, ChipHeight = 23, ChipGap = 6;
    const float plot = float(std::max(look.plot, 16)), content = std::max(1, across) * Column + std::max(0, across - 1) * Between, wide = content + Pad * 2;
    // Labels flow from left to right and wrap
    std::vector<Box> chipBoxes;
    float x = 0, y = 0;
    for (const auto &text : chips) {
      const float w = std::min(ink.width(text, chip) + ChipPad * 2, content);
      if (x > 0 && x + w > content) { x = 0; y += ChipHeight + ChipGap; }
      chipBoxes.push_back({x, y, w, ChipHeight});
      x += w + ChipGap;
    }
    const float chipsTall = chips.empty() ? 0 : y + ChipHeight, headerTall = ink.height(header), footerTall = ink.height(small), each = Label + LabelGap + plot;
    const float tall = Pad * 2 + chipsTall + (chips.empty() || !down ? 0 : Gap) + (down ? headerTall + Gap + each * down + Gap * (down - 1) : 0) + Gap + footerTall;

    const float naturalWidth = wide + Margin * 2, naturalHeight = tall + Margin * 2;
    if (maxWidth > 0) scale = std::min(scale, maxWidth / naturalWidth);
    if (maxHeight > 0) scale = std::min(scale, maxHeight / naturalHeight);
    scale = std::max(scale, 0.5f);
    const int width = int(std::ceil(naturalWidth * scale)), height = int(std::ceil(naturalHeight * scale));
    const Box card{Margin, Margin, wide, tall};
    const float left = card.x + Pad, headerTop = card.y + Pad + chipsTall + (chips.empty() || !down ? 0 : Gap), grid = headerTop + (down ? headerTall + Gap : 0);
    auto labelBox = [&](int column, int row) { return Box{left + column * (Column + Between), grid + row * (each + Gap), Column, Label}; };
    auto plotBox = [&](int column, int row) { const Box l = labelBox(column, row); return Box{l.x, l.bottom() + LabelGap, Column, plot}; };

    const CaptureEnd end = points.empty() ? CaptureEnd::Present : points.back().end;
    // Most of the card is the same every time: drawn once, then copied
    if (backdrop.width != width || backdrop.height != height || drawnScale != scale || !(drawnLook == look) || drawnChips != chips || drawnEnd != end) {
      if (!backdrop.begin(width, height, scale)) return false;
      const float factor = look.opacity / 0.95f; // what the colors were chosen at
      backdrop.shadow(card, p.radius, 12, 2, 0.45f * std::min(1.0f, factor));
      backdrop.box(card, p.radius, (p.surface & 0xffffff) | Colour(look.opacity * 255 + 0.5f) << 24);
      backdrop.outline(card.grown(-0.5f), p.radius, 1, fade(p.edge, std::min(factor, 255.0f / std::max(1u, p.edge >> 24))));
      for (size_t i = 0; i < chips.size(); ++i) {
        const Box b = chipBoxes[i].moved(left, card.y + Pad);
        backdrop.box(b, ChipHeight / 2, p.chip);
        backdrop.text({b.x + ChipPad, b.y, b.w - ChipPad * 2 + 1, b.h}, chips[i], chip, p.text, Align::Centre, b.w >= content);
      }
      if (down) backdrop.text({left, headerTop, content, headerTall}, L"LAST " + std::to_wstring(look.seconds) + L" SECONDS", header, p.quiet);
      for (int column = 0; column < across; ++column) for (int row = 0; row < int(columns[column].size()); ++row) {
        backdrop.text(labelBox(column, row), graphName(*columns[column][size_t(row)], end), label, p.text);
        const Box b = plotBox(column, row);
        backdrop.box(b, p.plotRadius, fade(p.plot, std::min(factor, 255.0f / (p.plot >> 24))));
        backdrop.line({b.x + 1, b.middle()}, {b.right() - 1, b.middle()}, 1, Grid);
      }
      if (!backdrop.end()) return false;
      drawnScale = scale; drawnLook = look; drawnChips = chips; drawnEnd = end;
    }
    if (!c.begin(width, height, scale, &backdrop)) return false;

    // All frametime graphs share one view of their combined spread
    float fastest = 0, slowest = 0;
    bool any = false;
    for (const GraphSpec &g : GRAPHS) if ((g.flags & GraphSpec::FrameRate) && (look.visible & (1u << g.id))) for (const Point &at : points) {
      const Value &v = at.main[g.id];
      if (!v.has) continue;
      fastest = any ? std::min(fastest, v.low) : v.low; slowest = any ? std::max(slowest, v.high) : v.high;
      any = true;
    }
    const float target = info.fps > 0 ? 1000.0f / info.fps : 0;
    for (int column = 0; column < across; ++column) for (int row = 0; row < int(columns[column].size()); ++row) {
      const GraphSpec &g = *columns[column][size_t(row)];
      const Value now = points.empty() ? Value() : points.back().main[g.id];
      Box b = labelBox(column, row);
      auto beside = [&](const std::wstring &text, Colour colour) { c.text(b, text, small, colour, Align::Right); b.w -= ink.width(text, small); };
      if (now.has && g.id == CaptureToDisplay && points.back().estimated) beside(L"  (estimated)", p.quiet);
      else if (now.has && (g.flags & GraphSpec::FrameRate)) beside(L"  (" + std::to_wstring(now.mean > 0 ? int(std::lround(1000 / now.mean)) : 0) + L" FPS)", p.quiet);
      else if (now.has && g.secondName) {
        float amount = points.back().second[g.id];
        if (g.flags & GraphSpec::SumSecond) { amount = 0; for (const Point &at : points) amount += at.second[g.id]; }
        beside(L"  (" + signless(amount, g.flags & GraphSpec::SumSecond ? 0 : g.decimals) + L" " + g.secondName + L")", g.secondColour);
      }
      c.text(b, now.has ? signless(now.mean, g.decimals) + g.unit : L"--", value, now.has ? 0xffffffff : p.quiet, Align::Right);
      plotData(c, plotBox(column, row), g, points, look.seconds * 10, g.flags & GraphSpec::FrameRate ? target : 0, fastest, slowest, small, p);
    }
    c.text({left, card.bottom() - Pad - footerTall, content, footerTall}, L"Overlay cost:  " + account(L"paint", painting) + L"  \u00b7  " + account(L"upload", uploading), small, p.quiet, Align::Left, true);
    return c.end();
  }

private:
  struct Palette { Colour surface, edge, text, quiet, chip, plot; float radius, plotRadius; };
  static constexpr Palette Tv = {0xff151923, 0x0fffffff, 0xffeef1f6, 0xffa7aebd, 0xb32b3142, 0x990b0d12, 12, 4},
                           Desktop = {0xf2303030, 0x14ffffff, 0xffffffff, 0xb3ffffff, 0x1fffffff, 0x4d000000, 4, 2};
  static constexpr Colour Grid = 0x1fffffff, Target = 0x70ffffff;

  Ink &ink;
  Canvas backdrop;
  float drawnScale = 0;
  Look drawnLook;
  std::vector<std::wstring> drawnChips;
  CaptureEnd drawnEnd = CaptureEnd::Present;

  // Too small to show reads as zero, not as "-0.00"
  static std::wstring signless(float v, int decimals) { return decimal(std::fabs(v) < 0.5f * std::pow(10.0f, float(-decimals)) ? 0 : v, decimals); }
  static std::wstring account(const wchar_t *name, const Cost &cost) {
    if (cost.values.empty()) return std::wstring(name) + L" --";
    float sum = 0, peak = 0;
    for (float v : cost.values) { sum += v; peak = std::max(peak, v); }
    const int decimals = peak < 1 ? 2 : 1;
    return std::wstring(name) + L" " + decimal(sum / float(cost.values.size()), decimals) + L" ms (peak " + decimal(peak, decimals) + L")";
  }
  void plotData(Canvas &c, const Box &b, const GraphSpec &g, const std::deque<Point> &points, int most, float target, float fastest, float slowest,
                const Type &small, const Palette &p) {
    const bool symmetric = g.flags & GraphSpec::Symmetric, second = g.secondName && !(g.flags & GraphSpec::SumSecond);
    // Against the spread, not only the mean, so a spike is never cut off
    float top = std::max(g.least, target), low = 0, high = 0;
    size_t first = points.size();
    for (size_t i = 0; i < points.size(); ++i) {
      const Value &v = points[i].main[g.id];
      if (!v.has) continue;
      low = first == points.size() ? v.low : std::min(low, v.low); high = first == points.size() ? v.high : std::max(high, v.high);
      first = std::min(first, i);
      top = std::max(top, symmetric ? std::max(std::fabs(v.low), std::fabs(v.high)) : v.high);
      if (second) top = std::max(top, symmetric ? std::fabs(points[i].second[g.id]) : points[i].second[g.id]);
    }
    const bool empty = first == points.size();
    float base = 0;
    if ((g.flags & GraphSpec::FrameRate) && !empty) { // a close view of the variation
      const float room = std::max(1.0f, (slowest - fastest) * 0.1f);
      base = std::max(0.0f, fastest - room); top = slowest + room;
    } else { top = niceCeil(top); if (symmetric) base = -top; }
    const float height = b.h / (top - base), step = b.w / float(std::max(1, most - 1));
    auto up = [&](float v) { return b.bottom() - std::clamp((v - base) * height, 0.0f, b.h); };
    auto across = [&](size_t i) { return b.right() - float(points.size() - 1 - i) * step; }; // the newest on the right

    if (target > base && target < top) c.line({b.x + 1, up(target)}, {b.right() - 1, up(target)}, 1, Target, true);
    if (!empty && most > 1) {
      std::vector<Spot> line, shape, other;
      for (size_t i = first; i < points.size(); ++i) line.push_back({across(i), up(points[i].main[g.id].mean)});
      if (g.flags & GraphSpec::Spread) {
        for (size_t i = first; i < points.size(); ++i) shape.push_back({across(i), up(points[i].main[g.id].high)});
        for (size_t i = points.size(); i-- > first;) shape.push_back({across(i), up(points[i].main[g.id].low)});
      } else {
        shape = line;
        shape.push_back({line.back().x, symmetric ? b.middle() : b.bottom()}); shape.push_back({line.front().x, symmetric ? b.middle() : b.bottom()});
      }
      c.clip(b);
      c.area(shape, (g.colour & 0xffffff) | (g.flags & GraphSpec::Spread ? 0x40000000 : 0x4d000000));
      c.lines(line, 1.5f, g.colour);
      if (second) {
        for (size_t i = first; i < points.size(); ++i) other.push_back({across(i), up(points[i].second[g.id])});
        c.lines(other, 1.5f, g.secondColour);
      }
      c.unclip();
    }
    // The range as numbers
    c.text({b.x + 6, b.y + 2, b.w - 12, ink.height(small)}, empty ? L"--" : decimal(low, g.decimals) + L" - " + decimal(high, g.decimals), small, p.quiet);
  }
};
