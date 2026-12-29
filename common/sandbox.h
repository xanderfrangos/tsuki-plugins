#pragma once
// Whether Tsuki runs this plugin in its sandbox: in a process apart from Tsuki,
// with no GPU, files, network, other plugins or real controllers.
// Tsuki doesn't say so, but only there every plugin's file has the name "provider".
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
    return file.size() > 13 && !_wcsicmp(file.c_str() + file.size() - 13, L"\\provider.dll");
#else
    Dl_info info{};
    return dladdr(&here, &info) && info.dli_fname && std::string(info.dli_fname) == "/core-plugins/provider.so";
#endif
  }();
  return is;
}
