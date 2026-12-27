#pragma once
// LS1 comes from the user's Lossless Scaling. Its shaders are read from the
// installed Lossless.dll when a stream starts, and never copied or stored.
#include <d3d11.h>
#include <windows.h>
#include <wrl/client.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace Ls1 {
using Shaders = Microsoft::WRL::ComPtr<ID3D11ComputeShader>[4];

inline std::wstring registry(HKEY root, const wchar_t *key, const wchar_t *name) {
  wchar_t text[1024] = L"";
  DWORD size = sizeof(text) - sizeof(wchar_t);
  return RegGetValueW(root, key, name, RRF_RT_REG_SZ, nullptr, text, &size) ? std::wstring() : std::wstring(text);
}
inline std::wstring find() {
  if (const wchar_t *path = _wgetenv(L"MOONLIGHT_LOSSLESS_SCALING_DLL")) return GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES ? L"" : path;
  std::vector<std::wstring> folders;
  for (std::wstring steam : {registry(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath"),
                             registry(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath"),
                             registry(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath")}) {
    if (steam.empty()) continue;
    folders.push_back(steam);
    // The other library folders are listed in lines like: "path"  "D:\\Games"
    FILE *list = _wfopen((steam + L"\\steamapps\\libraryfolders.vdf").c_str(), L"rb");
    if (!list) continue;
    char line[2048];
    while (std::fgets(line, sizeof(line), list)) {
      char *at = std::strstr(line, "\"path\"");
      at = at ? std::strchr(at + 6, '"') : nullptr;
      if (!at) continue;
      std::string path;
      for (++at; *at && *at != '"'; ++at) { if (*at == '\\' && at[1] == '\\') ++at; path += *at; }
      std::wstring wide(path.size() + 1, L'\0');
      wide.resize(MultiByteToWideChar(CP_UTF8, 0, path.data(), int(path.size()), wide.data(), int(wide.size())));
      folders.push_back(wide);
    }
    std::fclose(list);
  }
  for (const std::wstring &folder : folders) {
    const std::wstring path = folder + L"\\steamapps\\common\\Lossless Scaling\\Lossless.dll";
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return path;
  }
  return {};
}
// Sharpness has five steps, each with three shaders. The fourth shader is shared.
inline bool load(ID3D11Device *device, int variant, Shaders &out) {
  const std::wstring path = find();
  if (path.empty()) { std::fprintf(stderr, "[scaler] LS1 needs Lossless Scaling from Steam, which was not found\n"); return false; }
  for (DXGI_FORMAT format : {DXGI_FORMAT_R8_SNORM, DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R16G16B16A16_FLOAT}) {
    D3D11_FEATURE_DATA_FORMAT_SUPPORT2 support{format, 0};
    if (FAILED(device->CheckFeatureSupport(D3D11_FEATURE_FORMAT_SUPPORT2, &support, sizeof(support))) ||
        !(support.OutFormatSupport2 & D3D11_FORMAT_SUPPORT2_UAV_TYPED_STORE)) {
      std::fprintf(stderr, "[scaler] this GPU can't run LS1\n");
      return false;
    }
  }
  // Mapped as data: none of its code runs.
  HMODULE dll = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
  if (!dll) { std::fprintf(stderr, "[scaler] could not open Lossless.dll (error %lu)\n", GetLastError()); return false; }
  const int ids[4] = {147 + variant * 3, 148 + variant * 3, 149 + variant * 3, 146};
  bool ok = true;
  for (int i = 0; ok && i < 4; ++i) {
    HRSRC resource = FindResourceW(dll, MAKEINTRESOURCEW(ids[i]), MAKEINTRESOURCEW(10));
    HGLOBAL loaded = resource ? LoadResource(dll, resource) : nullptr;
    const void *code = loaded ? LockResource(loaded) : nullptr;
    const DWORD size = resource ? SizeofResource(dll, resource) : 0;
    ok = code && size >= 32 && !std::memcmp(code, "DXBC", 4) &&
         SUCCEEDED(device->CreateComputeShader(code, size, nullptr, out[i].ReleaseAndGetAddressOf()));
    if (!ok) std::fprintf(stderr, "[scaler] this version of Lossless Scaling has no usable LS1 shader %d\n", ids[i]);
  }
  FreeLibrary(dll);
  return ok;
}
}
