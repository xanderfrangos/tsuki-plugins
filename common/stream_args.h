#pragma once
// What this stream was started with, from Tsuki's command line, and for a stream
// from our Gamepad UI, from a note that launcher leaves in the environment.
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "json.h"
#include "look.h"
#include "sandbox.h"

struct StreamArgs {
  std::string address, app; // empty for the test clip
  std::string name;         // the game's, if the launcher said
  bool stats = false, vsync = true, vrr = false;
  bool unknown = false;     // Tsuki's sandbox only tells about the stats
  bool vulkan = false;      // on Linux: Tsuki shows PyroWave, 10-bit and 4:4:4 with Vulkan, and the rest with OpenGL
  int vrrHistory = 0, vrrTolerance = 0; // in seconds and microseconds, 0 without VRR
  bool swapFaces = false, background = false, padMouse = false; // Tsuki's controller options
  // From the Gamepad UI. Changing one of these means connecting again, which
  // it does when the stream ends with an answer in this file.
  FilePath answer;
  std::string launch; // which start this is. The Gamepad UI ignores answers about another one
  int bitrate = 0, defaultBitrate = 0, minBitrate = 500, maxBitrate = 150000; // kbps
  bool vrrPossible = false;

  static StreamArgs read() {
    StreamArgs a;
    a.unknown = sandboxed();
#ifdef _WIN32
    int count = 0;
    if (LPWSTR *all = CommandLineToArgvW(GetCommandLineW(), &count)) {
      std::vector<std::string> v;
      for (int i = 1; i < count; ++i) v.push_back(narrow(all[i]));
      LocalFree(all);
      a.take(v);
    }
    wchar_t note[8192];
    const DWORD n = GetEnvironmentVariableW(L"TSUKI_GAMEPAD_UI_STREAM", note, 8192);
    if (n && n < 8192) a.takeNote(Json::parse(narrow(note)));
#else
    std::vector<std::string> v;
    if (std::FILE *f = std::fopen("/proc/self/cmdline", "rb")) {
      std::string one;
      bool first = true;
      for (int c; (c = std::fgetc(f)) != EOF;) {
        if (c) { one += char(c); continue; }
        if (!first) v.push_back(one);
        first = false;
        one.clear();
      }
      std::fclose(f);
    }
    a.take(v);
    if (const char *note = std::getenv("TSUKI_GAMEPAD_UI_STREAM")) a.takeNote(Json::parse(note));
#endif
    return a;
  }
  void take(const std::vector<std::string> &v) {
    if (v.size() >= 3 && v[0] == "stream") { address = v[1]; app = v[2]; }
    for (const std::string &s : v) {
      auto value = [&](const char *flag) { const std::string f = flag; return s.compare(0, f.size(), f) == 0 ? s.substr(f.size()) : std::string(); };
      if (s == "--stats") stats = true;
      const std::string mode = value("--presentation="), pad = value("--pad="), adaptive = value("--vrr="), rate = value("--bitrate="), profile = value("--profile=");
      const size_t comma = mode.find(',');
      if (comma != std::string::npos) vsync = mode[comma + 1] != '0';
      if (!adaptive.empty()) { vrr = adaptive[0] == '1'; if (vrr) std::sscanf(adaptive.c_str(), "1,%*[^,],%*d,%d,%d", &vrrHistory, &vrrTolerance); }
      if (pad.size() == 7) { swapFaces = pad[0] == '1'; background = pad[4] == '1'; padMouse = pad[6] == '1'; }
      if (!profile.empty()) vulkan = profile.compare(0, 8, "pyrowave") == 0 || profile.find("10") != std::string::npos || profile.find("-444") != std::string::npos;
      if (!rate.empty()) bitrate = std::atoi(rate.c_str());
    }
  }
  void takeNote(const Json &j) {
    if (j["app"].text != app || app.empty()) return; // about another stream
    name = j["name"].text; launch = j["launch"].text;
#ifdef _WIN32
    answer = wide(j["answer"].text);
#else
    answer = j["answer"].text;
#endif
    defaultBitrate = j["default_bitrate"].number(bitrate);
    minBitrate = j["min_bitrate"].number(minBitrate); maxBitrate = j["max_bitrate"].number(maxBitrate);
    vrrPossible = j["vrr_possible"].on();
  }
};
