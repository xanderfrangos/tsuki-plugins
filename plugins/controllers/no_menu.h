// Stands in for menu.h on Linux, where Tsuki can't show anything of ours over a
// stream. Without a menu, the buttons that open it disconnect, as they do in Tsuki.
#pragma once
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include "json.h"
#include "players.h"
#include "shared_files.h"

struct StreamArgs { bool background = false; static StreamArgs read() { return {}; } };
struct Menu {
  void playing(bool) {}
  void filter(std::vector<Pad> &, uint64_t) {}
  uint32_t presses(uint64_t) { return 0; }
  bool isOpen() const { return false; }
  static void *graphs(const char *) { return nullptr; }
  static std::string savedOrder() {
    std::ifstream f(sharedFolder() + "controllers.json", std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
  }
};
enum : uint32_t { STATS = BACK | L1 | R1 | 0x4000 };
