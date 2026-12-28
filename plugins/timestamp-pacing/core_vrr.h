#pragma once
// Tsuki's own pacing, core.vrr, which this plugin loads from Tsuki's folder and
// passes everything on to. Tsuki only runs one pacing plugin, so nothing else would.
#include <algorithm>
#include <cstdio>
#include <cstring>
#ifndef _WIN32
#include <dlfcn.h>
#endif
#include "look.h"
#include "pacing_provider.h"
#include "provider_settings.h"

struct CoreVrr {
  const M7PacingV1 *table = nullptr;

  // Once, and it stays loaded
  const M7PacingV1 *load() {
    if (table) return table;
#ifdef _WIN32
    library = LoadLibraryExW((programFolder() + L"core-plugins\\core.vrr.dll").c_str(), nullptr,
                             LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32); // as Tsuki does it
    const unsigned long error = library ? 0 : GetLastError();
#else
    library = dlopen((programFolder() + "core-plugins/core.vrr.so").c_str(), RTLD_NOW | RTLD_LOCAL);
    const char *error = library ? nullptr : dlerror();
#endif
    const auto get = reinterpret_cast<M7GetPacingV1>(find("m7_get_pacing_v1"));
    const M7PacingV1 *found = get ? get() : nullptr;
    if (m7_pacing_compatible(found)) return table = found;
#ifdef _WIN32
    std::fprintf(stderr, "[timestamp] Tsuki's own pacing can't be loaded (error %lu)\n", error);
#else
    std::fprintf(stderr, "[timestamp] Tsuki's own pacing can't be loaded: %s\n", error ? error : "it doesn't fit");
#endif
    return nullptr;
  }
  void *find(const char *name) const {
#ifdef _WIN32
    return library ? reinterpret_cast<void *>(GetProcAddress(library, name)) : nullptr;
#else
    return library ? dlsym(library, name) : nullptr;
#endif
  }
  int configure(const M7SettingV1 *settings) const {
    const auto set = reinterpret_cast<M7ConfigurePacingV1>(find("m7_configure_pacing_v1"));
    return set ? set(settings) : 0;
  }
  // Its functions, to replace some of. The rest are called with what its open returned.
  M7PacingV1 copy() const {
    M7PacingV1 t{};
    const uint32_t size = uint32_t(std::min<size_t>(table->size, sizeof t));
    std::memcpy(static_cast<void *>(&t), table, size);
    t.size = size;
    return t;
  }

private:
#ifdef _WIN32
  HMODULE library = nullptr;
#else
  void *library = nullptr;
#endif
};
// Tsuki gives us our settings and not those of core.vrr, which wants to have this one
constexpr M7SettingV1 CoreVrrSettings[] = {{"graph_line_width", "2"}, {nullptr, nullptr}};
