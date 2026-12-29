#pragma once
// Settings for plugins built with TSUKI_REPLACES. They take the place of parts that
// Tsuki has no settings page for, so the Gamepad UI keeps theirs in settings.json, in the
// shared folder: {"<id of the Windows plugin>": {"<key>": value}}. This hands
// them over the way Tsuki does.
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "json.h"
#include "look.h"
#include "provider_settings.h"
#include "shared_files.h"

class FileSettings {
public:
  explicit FileSettings(const char *id) {
    const Json file = Json::parse(readFile(sharedFolder() + "settings.json"));
    for (const auto &m : file[id].members)
      if (m.second.kind == Json::Bool || m.second.kind == Json::Number || m.second.kind == Json::Text) values.emplace_back(m.first, m.second.text);
    for (const auto &v : values) list.push_back({v.first.c_str(), v.second.c_str()});
    list.push_back({nullptr, nullptr});
  }
  FileSettings(const FileSettings &) = delete;
  const StreamingSettingV1 *get() const { return list.data(); }

private:
  std::vector<std::pair<std::string, std::string>> values;
  std::vector<StreamingSettingV1> list;
};

// Changes some of them, and keeps the rest of the file
inline bool saveFileSettings(const std::string &id, const std::map<std::string, std::string> &changes) {
  const std::string path = sharedFolder() + "settings.json";
  const Json before = Json::parse(readFile(path));
  const auto raw = [](const Json &j) { return j.kind == Json::Text ? Json::quote(j.text) : j.text; };
  std::string all;
  bool found = false;
  const auto page = [&](const std::string &name, const Json &old) {
    std::map<std::string, std::string> values;
    for (const auto &m : old.members) if (!m.second.text.empty()) values[m.first] = raw(m.second);
    if (name == id) for (const auto &c : changes) { const Json j = Json::parse(c.second); values[c.first] = j.kind == Json::Bool || j.kind == Json::Number ? c.second : Json::quote(c.second); }
    std::string body;
    for (const auto &v : values) body += (body.empty() ? "" : ",") + Json::quote(v.first) + ":" + v.second;
    all += (all.empty() ? "" : ",") + Json::quote(name) + ":{" + body + "}";
  };
  for (const auto &m : before.members) { page(m.first, m.second); found |= m.first == id; }
  if (!found) page(id, {});
  return writeFile(path + ".new", "{" + all + "}") && !std::rename((path + ".new").c_str(), path.c_str());
}
