#pragma once
// Settings on Linux. There our plugins take the place of parts that Tsuki has no
// settings page for, so the Gamepad UI keeps theirs in settings.json, in the
// shared folder: {"<id of the Windows plugin>": {"<key>": value}}. This hands
// them over the way Tsuki does.
#include <cstdio>
#include <string>
#include <utility>
#include <vector>
#include "json.h"
#include "provider_settings.h"
#include "shared_files.h"

class FileSettings {
public:
  explicit FileSettings(const char *id) {
    std::string all;
    if (std::FILE *f = std::fopen((sharedFolder() + "settings.json").c_str(), "rb")) {
      char part[4096];
      for (size_t n; all.size() < 1 << 20 && (n = std::fread(part, 1, sizeof part, f)) > 0;) all.append(part, n);
      std::fclose(f);
    }
    const Json file = Json::parse(all);
    for (const auto &m : file[id].members)
      if (m.second.kind == Json::Bool || m.second.kind == Json::Number || m.second.kind == Json::Text) values.emplace_back(m.first, m.second.text);
    for (const auto &v : values) list.push_back({v.first.c_str(), v.second.c_str()});
    list.push_back({nullptr, nullptr});
  }
  FileSettings(const FileSettings &) = delete;
  const M7SettingV1 *get() const { return list.data(); }

private:
  std::vector<std::pair<std::string, std::string>> values;
  std::vector<M7SettingV1> list;
};
