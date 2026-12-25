#pragma once
// What our plugins share besides settings, as small JSON files next to Tsuki's
// plugin settings. The Gamepad UI writes them.
//   controllers.json  {"order": [identities], "off": [identities]}
//   games.json        stream settings for single games
#include <windows.h>
#include <string>

inline std::wstring sharedFolder(const std::wstring &tsuki) { // both with a slash at the end
  if (GetFileAttributesW((tsuki + L"portable.dat").c_str()) != INVALID_FILE_ATTRIBUTES) return tsuki + L"data\\xanderfrangos\\";
  wchar_t path[1024];
  const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", path, 1024);
  return n && n < 1024 ? std::wstring(path, n) + L"\\moonlight-7\\xanderfrangos\\" : L"";
}
