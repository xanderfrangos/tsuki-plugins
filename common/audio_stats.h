#pragma once
// Sound is played in a separate process, a child of the one with the picture.
// The Audio Buffer plugin writes its numbers to shared memory named after that
// parent, for the graphs. One writer, on the sound device's thread.
#include <windows.h>
#include <tlhelp32.h>
#include <atomic>
#include <cstdint>
#include <cstdio>

struct AudioStats {
  static constexpr uint32_t Version = 0x41530001;
  struct Request { float interval_ms, request_ms, buffered_ms; }; // interval 0: the first one
  std::atomic<uint32_t> version, count; // of requests. The last 256 are in recent[count % 256]
  std::atomic<uint32_t> target_ms, underruns, refused;
  Request recent[256];
  void add(const Request &r) {
    const uint32_t n = count.load(std::memory_order_relaxed);
    recent[n % 256] = r;
    count.store(n + 1, std::memory_order_release);
  }
};
static_assert(std::atomic<uint32_t>::is_always_lock_free, "shared between processes");

class AudioStatsMap {
public:
  ~AudioStatsMap() { close(); }
  // The writer passes its parent, the reader itself.
  bool open(DWORD viewer, bool create) {
    if (stats) return true;
    wchar_t name[64];
    std::swprintf(name, 64, L"Local\\tsuki-xanderfrangos-audio-%lu", (unsigned long)viewer);
    map = create ? CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(AudioStats), name) : OpenFileMappingW(FILE_MAP_READ, FALSE, name);
    stats = map ? static_cast<AudioStats *>(MapViewOfFile(map, create ? FILE_MAP_WRITE : FILE_MAP_READ, 0, 0, sizeof(AudioStats))) : nullptr;
    if (!stats) close();
    else if (create) stats->version = AudioStats::Version;
    return stats != nullptr;
  }
  void close() {
    if (stats) UnmapViewOfFile(stats);
    if (map) CloseHandle(map);
    stats = nullptr; map = nullptr;
  }
  static DWORD parent() {
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W e{};
    e.dwSize = sizeof(e);
    DWORD found = 0;
    if (all != INVALID_HANDLE_VALUE) {
      for (BOOL more = Process32FirstW(all, &e); more && !found; more = Process32NextW(all, &e)) if (e.th32ProcessID == GetCurrentProcessId()) found = e.th32ParentProcessID;
      CloseHandle(all);
    }
    return found;
  }
  AudioStats *stats = nullptr;

private:
  HANDLE map = nullptr;
};
