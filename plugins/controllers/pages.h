#pragma once
// What the in-stream menu can change while a stream runs: settings of our other
// plugins, if they are in this stream, and what our Gamepad UI can apply by
// connecting again.
#include <algorithm>
#include "json.h"
#include "live.h"
#include "menu_card.h"
#include "stream_args.h"
#include "timestamp_stats.h"

enum class Item {
  Disconnect, EndSession, PadMouse, Guide, Advanced,
  Stats, Settings, FullScreen, Minimize, MouseMode,
  VsyncPage, Vsync, Vrr, Bitrate, Timestamp,
  Downscaler, Fsr1, Fsr1Sharpness, Ls1, Ls1Sharpness, Mako, MakoSharpness, Dithering, Grain, Deband,
  Choice, None
};
struct Choice { std::string value; std::wstring label, note; };

class LiveRows {
public:
  static constexpr const wchar_t *SCALER = L"core.video-draw.xanderfrangos.scaler.dll", *TIMESTAMP = L"core.vrr.xanderfrangos.timestamp.dll";
  StreamArgs stream;

  static std::wstring label(Item i) {
    switch (i) {
      case Item::VsyncPage: case Item::Vsync: return L"V-Sync";
      case Item::Vrr: return L"VRR";
      case Item::Bitrate: return L"Bitrate";
      case Item::Timestamp: return L"Timestamp pacing";
      case Item::Downscaler: return L"Downscaling filter";
      case Item::Fsr1: return L"FSR1 upscaling";
      case Item::Fsr1Sharpness: return L"FSR1 sharpening";
      case Item::Ls1: return L"LS1 upscaling";
      case Item::Ls1Sharpness: return L"LS1 sharpening";
      case Item::Mako: return L"MAKO Scaler upscaling";
      case Item::MakoSharpness: return L"MAKO sharpening";
      case Item::Dithering: return L"Dither video";
      case Item::Grain: return L"Blue noise grain";
      case Item::Deband: return L"Reduce banding";
      default: return L"";
    }
  }
  // Only what makes a difference to this stream, as in the fork
  std::vector<Item> settings() const {
    std::vector<Item> all;
    if (!stream.answer.empty()) { all.push_back(Item::VsyncPage); all.push_back(Item::Bitrate); }
    else if (timestampFits()) all.push_back(Item::Timestamp);
    if (!plugin(SCALER)) return all;
    enum { LARGER = 1, SMALLER = 2, HDR = 4, HAS_LS1 = 8 };
    const uint32_t now = scalerState();
    const std::string up = value(Item::Fsr1);
    if (now & SMALLER) all.push_back(Item::Downscaler);
    // One that is on stays in the list, so it can always be turned off
    if (now & LARGER || up == "FSR1") all.push_back(Item::Fsr1);
    if (up == "FSR1") all.push_back(Item::Fsr1Sharpness);
    if ((now & LARGER && now & HAS_LS1 && !(now & HDR)) || up == "LS1") all.push_back(Item::Ls1);
    if (up == "LS1") all.push_back(Item::Ls1Sharpness);
    if (now & LARGER || up == "MAKO") all.push_back(Item::Mako);
    if (up == "MAKO") all.push_back(Item::MakoSharpness);
    all.push_back(Item::Dithering);
    if (value(Item::Dithering) != "Off" || value(Item::Grain) != "Off") all.push_back(Item::Grain);
    all.push_back(Item::Deband);
    return all;
  }
  std::vector<Item> vsyncPage() const {
    std::vector<Item> all{Item::Vsync};
    if (stream.vrrPossible || stream.vrr) all.push_back(Item::Vrr);
    if (timestampFits()) all.push_back(Item::Timestamp);
    return all;
  }
  // On the page of settings. Empty for one that opens a list
  bool toggles(Item i) const { return i == Item::Vsync || i == Item::Vrr || i == Item::Timestamp || i == Item::Fsr1 || i == Item::Ls1 || i == Item::Mako; }
  std::wstring shown(Item i) const {
    const auto onOff = [](bool on) { return std::wstring(on ? L"On" : L"Off"); };
    switch (i) {
      case Item::VsyncPage: return onOff(stream.vsync) + (stream.vrr ? L", VRR" : timestampFits() && value(Item::Timestamp) == "true" ? L", Timestamp" : L"");
      case Item::Vsync: return onOff(stream.vsync);
      case Item::Vrr: return onOff(stream.vrr);
      case Item::Timestamp: return onOff(value(i) == "true");
      case Item::Fsr1: return onOff(value(i) == "FSR1");
      case Item::Ls1: return onOff(value(i) == "LS1");
      case Item::Mako: return onOff(value(i) == "MAKO");
      case Item::Bitrate: return rate(stream.bitrate);
      default: break;
    }
    const std::string now = value(i);
    for (const Choice &c : choices(i)) if (c.value == now) return c.label;
    return wide(now);
  }
  std::vector<Choice> choices(Item i) const {
    std::vector<Choice> all;
    const auto steps = [&](int step, int usual) { for (int v = 0; v <= 100; v += step) all.push_back({std::to_string(v), std::to_wstring(v), v == usual ? L"Default" : L""}); };
    switch (i) {
      case Item::Downscaler: return {{"Off", L"Bilinear", L""}, {"Bicubic", L"Bicubic", L""}, {"Mitchell", L"Mitchell", L""}, {"Lanczos", L"Lanczos", L""}};
      case Item::Dithering: return {{"Off", L"Off", L""}, {"Fast", L"Fast", L""}, {"Balanced", L"Balanced", L""}};
      case Item::Grain: return {{"Off", L"Off", L""}, {"Light", L"Light", L""}, {"Medium", L"Medium", L""}, {"Strong", L"Strong", L""}};
      case Item::Deband: return {{"Off", L"Off", L""}, {"Grain only", L"Grain Only", L""}, {"Light", L"Light", L""}, {"Medium", L"Medium", L""}, {"Strong", L"Strong", L""}};
      case Item::Fsr1Sharpness: steps(10, 20); break;
      case Item::MakoSharpness: steps(10, 80); break;
      case Item::Ls1Sharpness: steps(25, -1); break;
      case Item::Bitrate: {
        // Around the default, in numbers that read well. The one in use is always there.
        std::vector<int> rates;
        const int usual = stream.defaultBitrate;
        for (const double by : {0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0}) {
          int kbps = int(std::lround(usual * by));
          if (by != 1.0) { const int step = kbps < 10000 ? 500 : kbps < 50000 ? 1000 : kbps < 200000 ? 5000 : 10000; kbps = std::max(step, (kbps + step / 2) / step * step); }
          rates.push_back(std::clamp(kbps, stream.minBitrate, std::max(stream.minBitrate, stream.maxBitrate)));
        }
        rates.push_back(stream.bitrate);
        std::sort(rates.begin(), rates.end());
        rates.erase(std::unique(rates.begin(), rates.end()), rates.end());
        for (const int kbps : rates) all.push_back({std::to_string(kbps), rate(kbps), kbps == usual ? L"Default" : L""});
        break;
      }
      default: break;
    }
    return all;
  }
  std::string value(Item i) const {
    if (i == Item::Bitrate) return std::to_string(stream.bitrate);
    const Place p = place(i);
    const TsukiLiveV1 *from = p.dll ? plugin(p.dll) : nullptr;
    char text[64];
    return from && from->get(from->self, p.key, text, sizeof(text)) >= 0 ? text : "";
  }
  // The value this row changes to when it is picked
  std::string other(Item i) const {
    const std::string now = value(i);
    switch (i) {
      case Item::Fsr1: return now == "FSR1" ? "Off" : "FSR1";
      case Item::Ls1: return now == "LS1" ? "Off" : "LS1";
      case Item::Mako: return now == "MAKO" ? "Off" : "MAKO";
      case Item::Vsync: return stream.vsync ? "false" : "true";
      case Item::Vrr: return stream.vrr ? "false" : "true";
      default: return now == "true" ? "false" : "true";
    }
  }
  // Applies it to the running stream. Tells where to save it, or that the stream
  // has to connect again, with what the Gamepad UI should change first.
  struct Change { std::string page, key, value, again; };
  Change change(Item i, const std::string &to) const {
    if (i == Item::Bitrate) return {"", "", "", to == value(i) ? "" : "{\"bitrate\":" + to + "}"};
    if (i == Item::Vsync) return {"", "", "", "{\"vsync\":" + to + "}"};
    if (i == Item::Vrr) return {"", "", "", "{\"vrr\":" + to + "}"};
    const Place p = place(i);
    const TsukiLiveV1 *at = p.dll ? plugin(p.dll) : nullptr;
    if (!at || value(i) == to || at->set(at->self, p.key, to.c_str()) != 1) return {};
    return {at->id, p.key, to, ""};
  }

private:
  struct Place { const wchar_t *dll; const char *key; };
  static Place place(Item i) {
    switch (i) {
      case Item::Timestamp: return {TIMESTAMP, "pacing"};
      case Item::Downscaler: return {SCALER, "downscaler"};
      case Item::Fsr1: case Item::Ls1: case Item::Mako: return {SCALER, "upscaler"};
      case Item::Fsr1Sharpness: return {SCALER, "fsr1_sharpness"};
      case Item::Ls1Sharpness: return {SCALER, "ls1_sharpness"};
      case Item::MakoSharpness: return {SCALER, "mako_sharpness"};
      case Item::Dithering: return {SCALER, "dithering"};
      case Item::Grain: return {SCALER, "grain"};
      case Item::Deband: return {SCALER, "debanding"};
      default: return {nullptr, nullptr};
    }
  }
  // Null if it isn't in this stream
  static const TsukiLiveV1 *plugin(const wchar_t *dll) {
    const TsukiLiveV1 *t = liveSettings(dll);
    char text[64];
    return t && t->get(t->self, dll == TIMESTAMP ? "pacing" : "upscaler", text, sizeof(text)) >= 0 ? t : nullptr;
  }
  static uint32_t scalerState() {
    const HMODULE dll = GetModuleHandleW(SCALER);
    const auto get = dll ? reinterpret_cast<uint32_t (*)()>(reinterpret_cast<void *>(GetProcAddress(dll, "tsuki_scaler_state_v1"))) : nullptr;
    return get ? get() : 0;
  }
  static bool timestampFits() { // in this stream's V-Sync and VRR mode
    const HMODULE dll = plugin(TIMESTAMP) ? GetModuleHandleW(TIMESTAMP) : nullptr;
    const auto get = dll ? reinterpret_cast<TsukiTimestampStatsV2>(reinterpret_cast<void *>(GetProcAddress(dll, "tsuki_timestamp_stats_v2"))) : nullptr;
    return get && get()->possible;
  }
  static std::wstring rate(int kbps) {
    std::wstring s = std::to_wstring(kbps / 1000);
    if (const int rest = (kbps % 1000 + 50) / 100; rest && rest < 10) s += L"." + std::to_wstring(rest);
    return s + L" Mbps";
  }
};
