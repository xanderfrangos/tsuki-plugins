#pragma once
// What our plugins share besides settings, as small JSON files next to Tsuki's
// plugin settings. The Gamepad UI writes them.
//   controllers.json  {"order": [identities], "off": [identities]}
//   games.json        stream settings for single games, from before Tsuki kept them
//   copied.json       {identity: {game: true}}, which of those Tsuki has now
//   interface.json    {"size": percent}, only for the Gamepad UI
#ifdef _WIN32
#include <windows.h>
#else
#include <cstdlib>
#endif
#include <string>

#ifdef _WIN32
inline std::wstring sharedFolder(const std::wstring &tsuki) { // both with a slash at the end
  if (GetFileAttributesW((tsuki + L"portable.dat").c_str()) != INVALID_FILE_ATTRIBUTES) return tsuki + L"data\\xanderfrangos\\";
  wchar_t path[1024];
  const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", path, 1024);
  return n && n < 1024 ? std::wstring(path, n) + L"\\tsuki\\xanderfrangos\\" : L"";
}
#else
inline std::string sharedFolder() { // with a slash at the end
  const char *data = std::getenv("XDG_DATA_HOME"), *home = std::getenv("HOME");
  const std::string base = data && *data == '/' ? data : home && *home == '/' ? std::string(home) + "/.local/share" : "";
  return base.empty() ? base : base + "/tsuki/xanderfrangos/";
}
#endif
