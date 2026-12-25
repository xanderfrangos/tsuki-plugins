#pragma once
// Sound is played in a separate process, a child of the one with the picture.
// The Audio Buffer plugin writes its numbers to shared memory named after that
// parent, for the graphs. One writer, on the sound device's thread.
#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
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
#ifdef _WIN32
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
  static DWORD self() { return GetCurrentProcessId(); }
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
#else
  bool open(pid_t viewer, bool create) {
    if (stats) return true;
    std::snprintf(name, sizeof name, "/tsuki-xanderfrangos-audio-%ld", long(viewer));
    const int file = shm_open(name, (create ? O_CREAT | O_RDWR : O_RDONLY) | O_CLOEXEC, 0600);
    owner = create && file >= 0;
    struct stat info{};
    if (file >= 0 && (create ? !ftruncate(file, sizeof(AudioStats)) : !fstat(file, &info) && info.st_size >= off_t(sizeof(AudioStats)))) {
      void *at = mmap(nullptr, sizeof(AudioStats), create ? PROT_READ | PROT_WRITE : PROT_READ, MAP_SHARED, file, 0);
      if (at != MAP_FAILED) stats = static_cast<AudioStats *>(at);
    }
    if (file >= 0) ::close(file);
    if (!stats) close();
    else if (create) stats->version = AudioStats::Version;
    return stats != nullptr;
  }
  void close() { // the writer takes the name with it. A reader keeps what it has
    if (stats) munmap(stats, sizeof(AudioStats));
    if (owner) shm_unlink(name);
    stats = nullptr; owner = false;
  }
  static pid_t self() { return getpid(); }
  static pid_t parent() { return getppid(); }
#endif
  AudioStats *stats = nullptr;

private:
#ifdef _WIN32
  HANDLE map = nullptr;
#else
  char name[64] = "";
  bool owner = false;
#endif
};
