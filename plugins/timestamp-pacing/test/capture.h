#pragma once
// Reads the frames of a session that the fork recorded
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

struct Frame { uint32_t number, rtp; uint64_t receive, assembled, decode; uint32_t lead; };

template <class Path> std::vector<Frame> read(const Path *path) {
  std::ifstream in(path);
  std::vector<Frame> out;
  std::map<std::string, size_t> at;
  std::string line;
  uint64_t last = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::vector<std::string> c;
    std::stringstream s(line);
    for (std::string v; std::getline(s, v, ',');) c.push_back(v);
    if (at.empty()) { for (size_t i = 0; i < c.size(); ++i) at[c[i]] = i; continue; }
    const auto get = [&](const char *name) -> uint64_t {
      const auto i = at.find(name);
      return i == at.end() || i->second >= c.size() || c[i->second].empty() ? 0 : std::strtoull(c[i->second].c_str(), nullptr, 10);
    };
    if (c[0] != "decoded" && c[0] != "arrival") continue; // the Windows and the Deck format
    const uint64_t submit = get("decode_submit_us"), done = get("decoder_output_us");
    Frame f{uint32_t(get("frame") + get("frame_number")), uint32_t(get("rtp") + get("rtp_timestamp")),
            get("receive_us"), get("reassembled_us"), 0, uint32_t(get("host_latency_us"))};
    if (!f.assembled || done < submit) continue;
    f.decode = std::min<uint64_t>(done - std::max(submit, std::min(last, done)), 20000);
    last = done;
    // Tsuki's estimate is the host latency plus half the round trip.
    if (f.lead) f.lead += 500;
    out.push_back(f);
  }
  return out;
}
