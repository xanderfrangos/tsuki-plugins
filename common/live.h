#pragma once
// Settings that can change during a stream. Tsuki hands a plugin its settings
// once. A plugin that can do better keeps them in here and exports them, so the
// in-stream menu can list and change them. Values are text, as Tsuki passes them.
//
//   LiveSettings live{"core.video-draw.xanderfrangos.scaler"};
//   TSUKI_LIVE(live)      // exports it, once per plugin file
//   live.load(settings);  // when the stream starts
//   live.version()        // changes with every change, so read the values again
#ifdef _WIN32
#include <windows.h>
#define TSUKI_EXPORT extern "C" __declspec(dllexport)
#else
#include <dlfcn.h>
#define TSUKI_EXPORT extern "C" __attribute__((visibility("default")))
#endif
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <initializer_list>
#include "provider_settings.h"

extern "C" {
typedef struct TsukiLiveV1 {
  uint32_t size;
  const char *id; // whose settings page this is
  void *self;
  // Copies the value and returns its length, or -1 without a stream or for an unknown key
  int32_t (*get)(void *self, const char *key, char *out, uint32_t capacity);
  // 1 if the running stream follows it from now on, otherwise 0
  int32_t (*set)(void *self, const char *key, const char *value);
} TsukiLiveV1;
typedef const TsukiLiveV1 *(*TsukiGetLiveV1)(void);
}

class LiveSettings {
public:
  explicit LiveSettings(const char *id) : table{sizeof(TsukiLiveV1), id, this,
    [](void *p, const char *key, char *out, uint32_t capacity) -> int32_t {
      auto &s = *static_cast<LiveSettings *>(p);
      std::lock_guard<std::mutex> hold(s.lock);
      const auto at = s.running ? s.values.find(key) : s.values.end();
      if (at == s.values.end() || at->second.size() >= capacity) return -1;
      memcpy(out, at->second.c_str(), at->second.size() + 1);
      return int32_t(at->second.size());
    },
    [](void *p, const char *key, const char *value) -> int32_t {
      auto &s = *static_cast<LiveSettings *>(p);
      std::lock_guard<std::mutex> hold(s.lock);
      const auto at = s.running ? s.values.find(key) : s.values.end();
      if (at == s.values.end()) return 0;
      if (at->second != value) { at->second = value; ++s.changes; }
      return 1;
    }} {}
  void load(const StreamingSettingV1 *settings) {
    std::lock_guard<std::mutex> hold(lock);
    values.clear();
    for (; settings && settings->key; ++settings) values[settings->key] = settings->value ? settings->value : "";
    running = true; ++changes;
  }
  void stop() { std::lock_guard<std::mutex> hold(lock); running = false; }
  uint32_t version() const { return changes; }

  std::string text(const char *key, const char *otherwise = "") { std::lock_guard<std::mutex> hold(lock); const auto at = values.find(key); return at == values.end() ? otherwise : at->second; }
  int number(const char *key, int otherwise) { const std::string s = text(key); return s.empty() ? otherwise : std::atoi(s.c_str()); }
  bool on(const char *key, bool otherwise) { const std::string s = text(key); return s.empty() ? otherwise : s == "true"; }
  int pick(const char *key, std::initializer_list<const char *> choices, int otherwise) {
    const std::string s = text(key);
    int i = 0;
    for (const char *c : choices) { if (s == c) return i; ++i; }
    return otherwise;
  }
  const TsukiLiveV1 table;

private:
  std::mutex lock;
  std::map<std::string, std::string> values;
  std::atomic<uint32_t> changes{0};
  bool running = false;
};
#define TSUKI_LIVE(name) TSUKI_EXPORT const TsukiLiveV1 *tsuki_live_v1() { return &name.table; }

// For the reader: another plugin's file, if it is in this stream. On Linux that
// is the name the library was built with (its soname), wherever Tsuki keeps it.
#ifdef _WIN32
using PluginFile = const wchar_t *;
#define PLUGIN_FILE(id) L"" id L".dll"
inline void *pluginExport(PluginFile file, const char *name) {
  const HMODULE module = GetModuleHandleW(file);
  return module ? reinterpret_cast<void *>(GetProcAddress(module, name)) : nullptr;
}
#else
using PluginFile = const char *;
#define PLUGIN_FILE(id) id ".so"
inline void *pluginExport(PluginFile file, const char *name) {
  void *module = dlopen(file, RTLD_NOW | RTLD_NOLOAD), *found = module ? dlsym(module, name) : nullptr;
  if (module) dlclose(module); // only gives back what this call took
  return found;
}
#endif
// Its settings, or null if it isn't in this stream
inline const TsukiLiveV1 *liveSettings(PluginFile file) {
  const auto get = reinterpret_cast<TsukiGetLiveV1>(pluginExport(file, "tsuki_live_v1"));
  return get ? get() : nullptr;
}
