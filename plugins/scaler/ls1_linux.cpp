// Adapted from the fork's ls1shaders.cpp. As it says: the resource IDs, bindings and
// the vkd3d-shader ABI follow MAKO's GPL-3.0-or-later LS1 implementation
// (eugeniosegala/MAKO, commit 0534110a381672dc33a285d45a61662ff06f44ae).
#include <dlfcn.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include "ls1_linux.h"

namespace fs = std::filesystem;
namespace {
using Bytes = std::vector<uint8_t>;
[[noreturn]] void fail(const std::string &why) { throw std::runtime_error(why); }

std::vector<fs::path> libraries() { // Steam's, with games in them
  std::vector<fs::path> all;
  const char *home = std::getenv("HOME");
  if (!home) return all;
  std::error_code none;
  const auto add = [&](const fs::path &p) { if (fs::is_directory(p / "steamapps/common", none) && std::find(all.begin(), all.end(), p) == all.end()) all.push_back(p); };
  for (const char *steam : {".local/share/Steam", ".steam/steam", ".var/app/com.valvesoftware.Steam/.local/share/Steam"}) {
    const fs::path root = fs::path(home) / steam;
    add(root);
    // The other folders are in lines like: "path"  "/run/media/deck/games"
    std::ifstream list(root / "steamapps/libraryfolders.vdf");
    for (std::string line; std::getline(list, line);) {
      const size_t key = line.find("\"path\""), from = key == std::string::npos ? key : line.find('"', key + 6), to = from == std::string::npos ? from : line.find('"', from + 1);
      if (to != std::string::npos) add(line.substr(from + 1, to - from - 1));
    }
  }
  return all;
}
std::string findDll() {
  if (const char *path = std::getenv("MOONLIGHT_LOSSLESS_SCALING_DLL")) return path;
  std::error_code none;
  for (const fs::path &l : libraries()) if (const fs::path p = l / "steamapps/common/Lossless Scaling/Lossless.dll"; fs::is_regular_file(p, none)) return p;
  return {};
}

// Reading a Windows library's resources. Everything is checked against the file's size.
uint32_t get(const Bytes &b, uint64_t at, int bytes = 4) {
  if (at + uint64_t(bytes) > b.size()) fail("Lossless.dll is damaged");
  uint32_t v = 0;
  for (int i = 0; i < bytes; ++i) v |= uint32_t(b[size_t(at) + size_t(i)]) << (8 * i);
  return v;
}
Bytes resource(const Bytes &dll, uint32_t id) {
  const uint64_t pe = get(dll, 60), optional = pe + 24;
  if (get(dll, 0, 2) != 0x5a4d || get(dll, pe) != 0x4550) fail("Lossless.dll is not a Windows library");
  const uint32_t root = get(dll, optional + (get(dll, optional, 2) == 0x20b ? 128 : 112));
  const uint64_t table = optional + get(dll, pe + 20, 2);
  const auto place = [&](uint32_t address) -> uint64_t {
    for (uint32_t i = 0; i < get(dll, pe + 6, 2); ++i) {
      const uint64_t s = table + i * 40;
      const uint32_t start = get(dll, s + 12), size = get(dll, s + 16);
      if (address >= start && address - start < size) return uint64_t(get(dll, s + 20)) + address - start;
    }
    fail("Lossless.dll has no usable resources");
  };
  const uint64_t base = place(root);
  const auto entry = [&](uint32_t folder, bool any, uint32_t wanted) {
    const uint64_t at = base + (folder & 0x7fffffff);
    const uint32_t count = get(dll, at + 12, 2) + get(dll, at + 14, 2);
    for (uint32_t i = 0; i < count; ++i) if (any || get(dll, at + 16 + i * 8) == wanted) return get(dll, at + 20 + i * 8);
    fail("this version of Lossless Scaling has no LS1 shader " + std::to_string(id));
  };
  const uint64_t leaf = base + entry(entry(entry(0, false, 10), false, id), true, 0);
  const uint64_t from = place(get(dll, leaf)), size = get(dll, leaf + 4);
  if (size < 32 || size > dll.size() || from > dll.size() - size || std::memcmp(&dll[size_t(from)], "DXBC", 4) || get(dll, from + 24) > size) fail("this version of Lossless Scaling has no usable LS1 shader " + std::to_string(id));
  return Bytes(dll.begin() + long(from), dll.begin() + long(from + size));
}

// The part of vkd3d_shader.h that this needs
enum : int { CompileInfo = 0, InterfaceInfo = 1, SpirvTargetInfo = 4 };
enum : int { DxbcTpf = 1, SpirvBinary = 1, Warnings = 2, OpenGl45 = 1, Vulkan10 = 2, ForCompute = 1000000000 };
enum : int { Texture = 0, Output = 1, Constants = 2, Sampler = 3 };
constexpr unsigned IsBuffer = 1, IsImage = 2, NoSampler = ~0u;
struct Code { const void *code; size_t size; };
struct Descriptor { unsigned set, binding, count; };
struct Binding { int type; unsigned space, index; int visibility; unsigned flags; Descriptor to; };
struct Combined { unsigned textureSpace, texture, samplerSpace, sampler; int visibility; unsigned flags; Descriptor to; };
struct Interface { int type; const void *next; const Binding *bindings; unsigned bindingCount; const void *push; unsigned pushCount; const Combined *combined; unsigned combinedCount; const void *counters; unsigned counterCount; };
struct Target { int type; const void *next; const char *entry; int environment; const void *extensions; unsigned extensionCount; const void *parameters; unsigned parameterCount; bool dual; const unsigned *swizzles; unsigned swizzleCount; };
struct Compile { int type; const void *next; Code source; int sourceType, targetType; const void *options; unsigned optionCount; int log; const char *name; };

struct Translator {
  void *library = nullptr;
  int (*compile)(const Compile *, Code *, char **) = nullptr;
  void (*freeCode)(Code *) = nullptr;
  void (*freeText)(char *) = nullptr;
  Translator() {
    std::vector<std::string> all;
    if (const char *path = std::getenv("MOONLIGHT_VKD3D_SHADER_PATH")) all.push_back(path);
    std::error_code none;
    for (const fs::path &l : libraries()) for (const char *runtime : {"SteamLinuxRuntime_4", "SteamLinuxRuntime_sniper", "SteamLinuxRuntime_soldier"})
      for (const auto &version : fs::directory_iterator(l / "steamapps/common" / runtime, none))
        for (const auto &file : fs::directory_iterator(version.path() / "files/lib/x86_64-linux-gnu", none))
          if (file.path().filename().string().rfind("libvkd3d-shader.so.1", 0) == 0) all.push_back(file.path());
    all.push_back("libvkd3d-shader.so.1");
    for (const std::string &path : all) {
      library = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
      if (!library) continue;
      compile = reinterpret_cast<decltype(compile)>(dlsym(library, "vkd3d_shader_compile"));
      freeCode = reinterpret_cast<decltype(freeCode)>(dlsym(library, "vkd3d_shader_free_shader_code"));
      freeText = reinterpret_cast<decltype(freeText)>(dlsym(library, "vkd3d_shader_free_messages"));
      if (compile && freeCode && freeText) return;
      dlclose(library);
      library = nullptr;
    }
  }
  ~Translator() { if (library) dlclose(library); }
  Translator(const Translator &) = delete;
};

struct Stage { uint32_t id; unsigned inputs; bool samples, constants; uint32_t format; }; // format: SPIR-V's name for the output's
enum : uint32_t { Rgba16f = 2, Rgba8 = 4, R8Snorm = 20 };

std::vector<uint32_t> translate(const Translator &t, const Bytes &dxbc, const Stage &s, bool gl) {
  std::vector<Binding> bindings;
  std::vector<Combined> combined;
  if (s.constants) bindings.push_back({Constants, 0, 0, ForCompute, IsBuffer, {0, gl ? LS1_GL_CONSTANTS : LS1_CONSTANTS, 1}});
  bindings.push_back({Output, 0, 0, ForCompute, IsImage, {0, gl ? LS1_GL_OUTPUT : LS1_OUTPUT, 1}});
  if (s.samples && !gl) bindings.push_back({Sampler, 0, 0, ForCompute, 0, {0, LS1_SAMPLER, 1}});
  for (unsigned i = 0; i < s.inputs; ++i) {
    if (gl) combined.push_back({0, i, 0, s.samples ? 0u : NoSampler, ForCompute, IsImage, {0, LS1_GL_INPUT + i, 1}});
    else bindings.push_back({Texture, 0, i, ForCompute, IsImage, {0, LS1_INPUT + i, 1}});
  }
  const Target target{SpirvTargetInfo, nullptr, nullptr, gl ? OpenGl45 : Vulkan10, nullptr, 0, nullptr, 0, false, nullptr, 0};
  const Interface layout{InterfaceInfo, &target, bindings.data(), unsigned(bindings.size()), nullptr, 0, combined.data(), unsigned(combined.size()), nullptr, 0};
  const std::string name = std::to_string(s.id);
  const Compile job{CompileInfo, &layout, {dxbc.data(), dxbc.size()}, DxbcTpf, SpirvBinary, nullptr, 0, Warnings, name.c_str()};
  Code out{};
  char *text = nullptr;
  const int result = t.compile(&job, &out, &text);
  const std::string said = text ? text : "";
  if (text) t.freeText(text);
  std::vector<uint32_t> code;
  if (!result && out.code) { code.resize(out.size / 4); std::memcpy(code.data(), out.code, code.size() * 4); }
  if (out.code) t.freeCode(&out);
  if (code.size() < 5 || code[0] != 0x07230203) fail("could not translate LS1's shader " + name + ": " + said);

  // Direct3D's shader doesn't name the format it writes. Naming it needs no extra GPU feature.
  bool named = false, extended = s.format != R8Snorm;
  for (size_t at = 5; at < code.size();) {
    enum { OpCapability = 17, OpTypeImage = 25, Shader = 1, ExtendedFormats = 49, WriteWithoutFormat = 56 };
    const size_t words = code[at] >> 16;
    const uint32_t op = code[at] & 0xffff;
    if (!words || words > code.size() - at) fail("LS1's shader " + name + " came out damaged");
    if (op == OpCapability && words >= 2) {
      if (code[at + 1] == WriteWithoutFormat) code[at + 1] = s.format == R8Snorm ? ExtendedFormats : Shader;
      extended |= code[at + 1] == ExtendedFormats;
    }
    if (op == OpTypeImage && words >= 9 && code[at + 7] == 2) { code[at + 8] = s.format; named = true; }
    at += words;
  }
  if (!named || !extended) fail("LS1's shader " + name + " writes in an unknown way");
  return code;
}
}

bool ls1Installed() {
  try { return !findDll().empty() && Translator().library; } catch (...) { return false; }
}
bool ls1Load(int variant, bool openGl, Ls1Code &out) {
  try {
    const std::string path = findDll();
    if (path.empty()) fail("LS1 needs Lossless Scaling from Steam, which was not found");
    std::error_code none;
    const uint64_t size = fs::is_regular_file(path, none) ? fs::file_size(path, none) : 0;
    Bytes dll(size < 1u << 30 ? size_t(size) : 0);
    std::ifstream file(path, std::ios::binary);
    if (dll.empty() || !file.read(reinterpret_cast<char *>(dll.data()), std::streamsize(dll.size()))) fail("could not read " + path);
    const Translator t;
    if (!t.library) fail("LS1 needs vkd3d-shader from the Steam Linux Runtime, which was not found");
    // Sharpness has five steps, each with three shaders. The fourth shader is shared.
    const uint32_t first = 147 + uint32_t(variant) * 3;
    const Stage stages[4] = {{first, 1, false, true, Rgba8}, {first + 1, 1, false, false, Rgba8}, {first + 2, 1, false, true, R8Snorm}, {146, 2, true, true, Rgba16f}};
    for (int i = 0; i < 4; ++i) out.stages[i] = translate(t, resource(dll, stages[i].id), stages[i], openGl);
    return true;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "[scaler] %s\n", e.what());
    return false;
  }
}
