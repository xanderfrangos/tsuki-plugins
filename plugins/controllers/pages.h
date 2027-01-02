#pragma once
// What the in-stream menu can change while a stream runs: settings of our other
// plugins, if they are in this stream, and what our Gamepad UI can apply by
// connecting again.
#include <algorithm>
#include <tuple>
#include "json.h"
#include "live.h"
#include "menu_card.h"
#include "stream_args.h"
#include "timestamp_stats.h"

enum class Item {
  Disconnect, EndSession, PadMouse, Guide, Advanced,
  Stats, Settings, FullScreen, Minimize, MouseMode,
  VsyncPage, Vsync, Vrr, Bitrate, Timestamp, Smoothing, Sharp,
  Fsr1, Fsr1Sharpness, Ls1, Ls1Sharpness, Mako, MakoSharpness, Dithering, Deband,
  Choice, None
};
struct Choice { std::string value; std::wstring label, note; };

class LiveRows {
public:
  static constexpr PluginFile SCALER = PLUGIN_FILE("core.video-draw.xanderfrangos.scaler"), TIMESTAMP = PLUGIN_FILE("core.vrr.xanderfrangos.timestamp"),
                              PICTURE = PLUGIN_FILE("core.video-draw.xanderfrangos.picture");
  StreamArgs stream;
  // In Tsuki's sandbox, settings go through Tsuki, which asks the user before each change
  struct Field { std::string contract, key, handle, revision, value; bool text = false; std::vector<std::string> choices; int min = 0, max = 0; };
  bool remote = false, known = false; // Tsuki answers, and says how this stream was started
  std::vector<Field> fields;
  // Takes in what Tsuki answered. Returns whether something is different.
  bool take(const Json &reply) {
    const bool was = remote;
    const auto before = std::make_tuple(known, stream.vsync, stream.vrr, stream.bitrate);
    std::string had, has;
    for (const Field &f : fields) had += f.contract + f.key + f.value + "\n";
    remote = bool(reply); known = known && remote;
    fields.clear();
    if (const Json &p = reply["profile"]) { known = true; stream.vsync = p["vsync"].on(); stream.vrr = p["vrr"].on(); stream.bitrate = p["kbps"].number(); }
    for (const auto &one : reply["fields"].members) {
      const Json &j = one.second;
      Field f{j["contract"].text, j["key"].text, j["handle"].text, j["revision"].text, j["value"].text, j["value"].kind == Json::Text, {}, j["min"].number(), j["max"].number()};
      for (const auto &c : j["choices"].members) f.choices.push_back(c.second.text);
      has += f.contract + f.key + f.value + "\n";
      fields.push_back(std::move(f));
    }
    return was != remote || had != has || before != std::make_tuple(known, stream.vsync, stream.vrr, stream.bitrate);
  }

  static std::wstring label(Item i) {
    switch (i) {
      case Item::VsyncPage: case Item::Vsync: return L"V-Sync";
      case Item::Vrr: return L"VRR";
      case Item::Bitrate: return L"Bitrate";
      case Item::Timestamp: return L"Timestamp pacing";
      case Item::Smoothing: return L"Timestamp smoothing";
      case Item::Sharp: return L"Sharper upscaling";
      case Item::Fsr1: return L"FSR1 upscaling";
      case Item::Fsr1Sharpness: return L"FSR1 sharpening";
      case Item::Ls1: return L"LS1 upscaling";
      case Item::Ls1Sharpness: return L"LS1 sharpening";
      case Item::Mako: return L"MAKO Scaler upscaling";
      case Item::MakoSharpness: return L"MAKO sharpening";
      case Item::Dithering: return L"Dither video";
      case Item::Deband: return L"Reduce banding";
      default: return L"";
    }
  }
  // Only what makes a difference to this stream, as in the fork
  std::vector<Item> settings() const {
    std::vector<Item> all;
    if (remote) {
      if (known) { all.push_back(Item::Vsync); all.push_back(Item::Bitrate); }
      const auto offer = [&](Item i) {
        const Field *f = field(i);
        const char *const up = upscaler(i);
        if (f && (!up || std::count(f->choices.begin(), f->choices.end(), up))) all.push_back(i);
      };
      offer(Item::Timestamp); if (value(Item::Timestamp) == "true") offer(Item::Smoothing);
      offer(Item::Sharp);
      // Tsuki doesn't tell whether the picture is enlarged, or LS1 is there
      const std::string up = value(Item::Fsr1);
      offer(Item::Fsr1); if (up == "FSR1") offer(Item::Fsr1Sharpness);
      offer(Item::Ls1); if (up == "LS1") offer(Item::Ls1Sharpness);
      offer(Item::Mako); if (up == "MAKO") offer(Item::MakoSharpness);
      offer(Item::Dithering); offer(Item::Deband);
      return all;
    }
    if (!stream.answer.empty()) { all.push_back(Item::VsyncPage); all.push_back(Item::Bitrate); }
    else addTimestamp(all);
    if (later()) { all.push_back(Item::Sharp); all.push_back(Item::Dithering); all.push_back(Item::Deband); }
    if (!plugin(SCALER)) return all;
    enum { LARGER = 1, HDR = 4, HAS_LS1 = 8 };
    const uint32_t now = scalerState();
    const std::string up = value(Item::Fsr1);
    // One that is on stays in the list, so it can always be turned off
    if (now & LARGER || up == "FSR1") all.push_back(Item::Fsr1);
    if (up == "FSR1") all.push_back(Item::Fsr1Sharpness);
    if ((now & LARGER && now & HAS_LS1 && !(now & HDR)) || up == "LS1") all.push_back(Item::Ls1);
    if (up == "LS1") all.push_back(Item::Ls1Sharpness);
    if (now & LARGER || up == "MAKO") all.push_back(Item::Mako);
    if (up == "MAKO") all.push_back(Item::MakoSharpness);
    all.push_back(Item::Dithering);
    all.push_back(Item::Deband);
    return all;
  }
  std::vector<Item> vsyncPage() const {
    std::vector<Item> all{Item::Vsync};
    if (stream.vrrPossible || stream.vrr) all.push_back(Item::Vrr);
    addTimestamp(all);
    return all;
  }
  // Without the sandbox, Picture Effects for the Sandbox only follows its settings from the next stream on
  bool later() const { return !remote && plugin(PICTURE) && !plugin(SCALER); }
  bool offers(Item i) const { const auto has = [&](const std::vector<Item> &all) { return std::count(all.begin(), all.end(), i) > 0; }; return has(settings()) || (!remote && has(vsyncPage())); }
  bool toggles(Item i) const { return i == Item::Vsync || i == Item::Vrr || i == Item::Timestamp || i == Item::Sharp || i == Item::Fsr1 || i == Item::Ls1 || i == Item::Mako; }
  std::wstring shown(Item i) const {
    const auto onOff = [](bool on) { return std::wstring(on ? L"On" : L"Off"); };
    switch (i) {
      case Item::VsyncPage: return onOff(stream.vsync) + (stream.vrr ? L", VRR" : timestampFits() && value(Item::Timestamp) == "true" ? L", Timestamp" : L"");
      case Item::Vsync: return onOff(stream.vsync);
      case Item::Vrr: return onOff(stream.vrr);
      case Item::Timestamp: case Item::Sharp: return onOff(value(i) == "true");
      case Item::Fsr1: case Item::Ls1: case Item::Mako: return onOff(value(i) == upscaler(i));
      case Item::Bitrate: return stream.bitrate || !remote ? rate(stream.bitrate) : L"Automatic";
      default: break;
    }
    const std::string now = value(i);
    for (const Choice &c : choices(i)) if (c.value == now) return c.label;
    return wide(now);
  }
  std::vector<Choice> choices(Item i) const {
    std::vector<Choice> all;
    if (const Field *f = field(i); f && !f->choices.empty()) { for (const std::string &c : f->choices) all.push_back({c, wide(c), L""}); return all; }
    const auto steps = [&](int step, int usual) {
      const Field *f = field(i);
      for (int v = 0; v <= 100; v += step) if (!f || f->max <= f->min || (v >= f->min && v <= f->max)) all.push_back({std::to_string(v), std::to_wstring(v), v == usual ? L"Default" : L""});
    };
    if (later() && i == Item::Dithering) return {{"Off", L"Off", L""}, {"Light", L"Light", L""}, {"Normal", L"Normal", L""}};
    if (later() && i == Item::Deband) return {{"Off", L"Off", L""}, {"Light", L"Light", L""}, {"Medium", L"Medium", L""}, {"Strong", L"Strong", L""}};
    switch (i) {
      case Item::Smoothing: return {{"Off", L"Off", L""}, {"Light", L"Light", L"Default"}, {"Standard", L"Standard", L""}};
      case Item::Dithering: return {{"Off", L"Off", L""}, {"Fast", L"Fast", L""}, {"Balanced", L"Balanced", L""}};
      case Item::Deband: return {{"Off", L"Off", L""}, {"Grain only", L"Grain Only", L""}, {"Light", L"Light", L""}, {"Medium", L"Medium", L""}, {"Strong", L"Strong", L""}};
      case Item::Fsr1Sharpness: steps(10, 20); break;
      case Item::MakoSharpness: steps(10, 80); break;
      case Item::Ls1Sharpness: steps(25, -1); break;
      case Item::Bitrate: {
        // Around the default, in numbers that read well. The one in use is always there.
        std::vector<int> rates;
        if (remote) { // Tsuki doesn't tell what is usual or possible here. Any of these fits every format, but Automatic (0) would be 8 Mbps
          rates = {5000, 10000, 15000, 20000, 30000, 40000, 50000, 75000, 100000, 150000, 200000, 300000, 500000, stream.bitrate};
          std::sort(rates.begin(), rates.end());
          rates.erase(std::unique(rates.begin(), rates.end()), rates.end());
          for (const int kbps : rates) all.push_back({std::to_string(kbps), kbps ? rate(kbps) : L"Automatic", L""});
          break;
        }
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
    if (const Field *f = field(i)) return f->value;
    const Place p = place(i);
    const TsukiLiveV1 *from = p.dll ? plugin(p.dll) : nullptr;
    char text[64];
    return from && from->get(from->self, p.key, text, sizeof(text)) >= 0 ? text : "";
  }
  // The value this row changes to when it is picked
  std::string other(Item i) const {
    const std::string now = value(i);
    switch (i) {
      case Item::Fsr1: case Item::Ls1: case Item::Mako: return now == upscaler(i) ? "Off" : upscaler(i);
      case Item::Vsync: return stream.vsync ? "false" : "true";
      case Item::Vrr: return stream.vrr ? "false" : "true";
      default: return now == "true" ? "false" : "true";
    }
  }
  // Applies it to the running stream. Tells where to save it, or that the stream
  // has to connect again, with what the Gamepad UI should change first.
  struct Change {
    std::string page, key, value, again, ask; // the last is what to ask Tsuki for instead
    bool later = false, failed = false;       // for the next stream only, or not even that
  };
  Change change(Item i, const std::string &to) const {
    if (remote) {
      const Field *f = field(i);
      if (to == (i == Item::Vsync ? stream.vsync ? "true" : "false" : value(i))) return {};
      if (i == Item::Vsync || i == Item::Bitrate) return {"", "", "", "", std::string("{\"op\":\"reconnect\",\"patch\":{\"video\":{\"") + (i == Item::Vsync ? "vsync" : "kbps") + "\":" + to + "}}}"};
      if (!f) return {};
      return {"", "", "", "", "{\"op\":\"set\",\"handle\":" + f->handle + ",\"revision\":" + Json::quote(f->revision) + ",\"value\":" + (f->text ? Json::quote(to) : to) + "}"};
    }
    if (i == Item::Bitrate) return {"", "", "", to == value(i) ? "" : again("bitrate", to), ""};
    if (i == Item::Vsync) return {"", "", "", again("vsync", to), ""};
    if (i == Item::Vrr) return {"", "", "", again("vrr", to), ""};
    if (value(i) == to) return {};
    const Place p = place(i);
    const TsukiLiveV1 *at = p.dll ? plugin(p.dll) : nullptr;
    const int32_t how = at ? at->set(at->self, p.key, to.c_str()) : 0;
    if (how != 1 && how != 2) return {"", "", "", "", "", false, true};
    return {at->id, p.key, to, "", "", how == 2};
  }

private:
  const Field *field(Item i) const {
    const char *const contract = i == Item::Timestamp || i == Item::Smoothing ? "video-pacing/1" : "video-draw/1";
    const char *const key = place(i).key;
    const Field *found = nullptr;
    if (remote && key) for (const Field &f : fields) if (f.contract == contract && f.key == key) { if (found) return nullptr; found = &f; } // two plugins have it, so which one is meant isn't known
    return found;
  }
  // For the Gamepad UI, which ignores it if it was about another start
  std::string again(const char *what, const std::string &to) const { return std::string("{\"") + what + "\":" + to + (stream.launch.empty() ? "" : ",\"launch\":" + Json::quote(stream.launch)) + "}"; }
  static const char *upscaler(Item i) { return i == Item::Fsr1 ? "FSR1" : i == Item::Ls1 ? "LS1" : i == Item::Mako ? "MAKO" : nullptr; }
  void addTimestamp(std::vector<Item> &all) const {
    if (!timestampFits()) return;
    all.push_back(Item::Timestamp);
    if (value(Item::Timestamp) == "true" && !value(Item::Smoothing).empty()) all.push_back(Item::Smoothing);
  }
  struct Place { PluginFile dll; const char *key; };
  static Place place(Item i) {
    const PluginFile effects = plugin(SCALER) ? SCALER : PICTURE;
    switch (i) {
      case Item::Timestamp: return {TIMESTAMP, "pacing"};
      case Item::Smoothing: return {TIMESTAMP, "smoothing"};
      case Item::Sharp: return {PICTURE, "sharp"};
      case Item::Fsr1: case Item::Ls1: case Item::Mako: return {SCALER, "upscaler"};
      case Item::Fsr1Sharpness: return {SCALER, "fsr1_sharpness"};
      case Item::Ls1Sharpness: return {SCALER, "ls1_sharpness"};
      case Item::MakoSharpness: return {SCALER, "mako_sharpness"};
      case Item::Dithering: return {effects, "dithering"};
      case Item::Deband: return {effects, "debanding"};
      default: return {nullptr, nullptr};
    }
  }
  // Null if it isn't in this stream
  static const TsukiLiveV1 *plugin(PluginFile dll) {
    const TsukiLiveV1 *t = liveSettings(dll);
    char text[64];
    return t && t->get(t->self, dll == TIMESTAMP ? "pacing" : dll == PICTURE ? "sharp" : "upscaler", text, sizeof(text)) >= 0 ? t : nullptr;
  }
  static uint32_t scalerState() {
    const auto get = reinterpret_cast<uint32_t (*)()>(pluginExport(SCALER, "tsuki_scaler_state_v1"));
    return get ? get() : 0;
  }
  static bool timestampFits() { // in this stream's V-Sync and VRR mode
    const auto get = plugin(TIMESTAMP) ? reinterpret_cast<TsukiTimestampStatsV2>(pluginExport(TIMESTAMP, "tsuki_timestamp_stats_v2")) : nullptr;
    return get && get()->possible;
  }
  static std::wstring rate(int kbps) {
    std::wstring s = std::to_wstring(kbps / 1000);
    if (const int rest = (kbps % 1000 + 50) / 100; rest && rest < 10) s += L"." + std::to_wstring(rest);
    return s + L" Mbps";
  }
};
