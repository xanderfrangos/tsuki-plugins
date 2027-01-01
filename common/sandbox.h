#pragma once
// Whether Tsuki runs this plugin in its sandbox: in a process apart from Tsuki, with no
// files, network, other plugins or real controllers, and a graphics card only if the user
// gave it one. Tsuki says so when it opens a plugin, with STREAMING_OPEN_ISOLATED. This is
// for the parts it doesn't tell, and goes by the names that only the sandbox gives our files.
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include <string>

inline bool sandboxed() {
  static const bool is = [] {
    static const char here = 0;
#ifdef _WIN32
    HMODULE module = nullptr;
    wchar_t path[1024];
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&here), &module);
    const DWORD n = GetModuleFileNameW(module, path, 1024);
    const std::wstring file(path, n < 1024 ? n : 0);
    const wchar_t *const name = file.c_str() + file.find_last_of(L"\\/") + 1;
    return !_wcsicmp(name, L"provider.dll") || !_wcsnicmp(name, L"isolated-", 9);
#else
    Dl_info info{};
    const std::string file = dladdr(&here, &info) && info.dli_fname ? info.dli_fname : "";
    return file == "/core-plugins/provider.so" || file.compare(0, 23, "/core-plugins/isolated-") == 0;
#endif
  }();
  return is;
}
