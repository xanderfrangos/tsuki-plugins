#pragma once
// The fork draws over the stream in two styles: Desktop, after its normal
// window, and TV, after its Gamepad UI. Automatic follows the launcher that
// Tsuki is set to start with.
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#include <cstdlib>
#endif
#include <cstdio>
#include <cstring>
#include <string>

#ifdef _WIN32
using FilePath = std::wstring;
inline std::wstring programFolder() { // where moonlight-7.exe is, with a slash
  wchar_t path[1024];
  const DWORD n = GetModuleFileNameW(nullptr, path, 1024);
  std::wstring s(path, n < 1024 ? n : 0);
  return s.substr(0, s.find_last_of(L"\\/") + 1);
}
inline std::string readFile(const std::wstring &path) {
  std::string s;
  const HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return s;
  char part[4096]; DWORD n = 0;
  while (s.size() < (1u << 20) && ReadFile(f, part, sizeof(part), &n, nullptr) && n) s.append(part, n);
  CloseHandle(f);
  return s;
}
inline bool writeFile(const FilePath &path, const std::string &s) {
  const HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  DWORD n = 0;
  const bool ok = f != INVALID_HANDLE_VALUE && WriteFile(f, s.data(), DWORD(s.size()), &n, nullptr);
  if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
  return ok;
}
inline bool gamepadLauncher() {
  return readFile(programFolder() + L"UI\\core-plugins\\launcher-ui.json").find("\"core.launcher-ui.xanderfrangos.gamepad\"") != std::string::npos;
}
#else
using FilePath = std::string;
inline std::string programFolder() { // where moonlight-7 is, with a slash
  char path[4096];
  const ssize_t n = readlink("/proc/self/exe", path, sizeof path);
  const std::string s(path, n > 0 ? size_t(n) : 0);
  return s.substr(0, s.rfind('/') + 1);
}
inline std::string readFile(const std::string &path) {
  std::string s;
  std::FILE *f = std::fopen(path.c_str(), "rbe");
  char part[4096];
  for (size_t n; f && s.size() < (1u << 20) && (n = std::fread(part, 1, sizeof part, f)) > 0;) s.append(part, n);
  if (f) std::fclose(f);
  return s;
}
inline bool writeFile(const std::string &path, const std::string &s) {
  std::FILE *f = std::fopen(path.c_str(), "wbe");
  const bool ok = f && std::fwrite(s.data(), 1, s.size(), f) == s.size();
  return f && !std::fclose(f) && ok;
}
inline bool gamepadLauncher() { return std::getenv("TSUKI_GAMEPAD_UI_STREAM"); } // ours says so when it starts a stream
#endif
// From the "look" setting
inline bool tvLook(const char *setting) {
  if (setting && !std::strcmp(setting, "Desktop")) return false;
  if (setting && !std::strcmp(setting, "Gamepad UI")) return true;
  return gamepadLauncher();
}
