#pragma once
// The fork draws over the stream in two styles: Desktop, after its normal
// window, and TV, after its Gamepad UI. Automatic follows the launcher that
// Tsuki is set to start with.
#include <windows.h>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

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
inline bool gamepadLauncher() {
  return readFile(programFolder() + L"UI\\core-plugins\\launcher-ui.json").find("\"core.launcher-ui.xanderfrangos.gamepad\"") != std::string::npos;
}
// From the "look" setting
inline bool tvLook(const char *setting) {
  if (setting && !std::strcmp(setting, "Desktop")) return false;
  if (setting && !std::strcmp(setting, "Gamepad UI")) return true;
  return gamepadLauncher();
}
