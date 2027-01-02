#pragma once
// Asks Tsuki for things during a stream: what the menu and the graphs can't find
// out or do themselves in its sandbox. A session-hooks/1 plugin sends these requests,
// which Tsuki calls viewer/1. A client-protocol/1 plugin with the same end of its
// ID lists what may be asked for.
//
// Tsuki asks the user before it reconnects the stream or ends the session. Tsuki
// 1.0.8 also asks once whether the plugin may do any of this, and before every
// change. Without the sandbox it would do so at every stream, and nothing here is
// needed, so then nothing is sent.
//
// Not safe for several threads. The owner has a lock.
#include <cstring>
#include <deque>
#include <string>
#include "json.h"
#include "sandbox.h"
#include "session_hooks.h"

class Viewer {
public:
  bool asks = sandboxed();
  bool allowed = false; // Tsuki answers, and the user agreed if it asked
  bool visible = false; // Tsuki's stats

  void restart() { const bool was = asks; *this = Viewer(); asks = was; }
  // Something to do, which Tsuki may ask the user about first
  void ask(const std::string &request) { if (allowed && wanted.size() < 4) wanted.push_back(request); }
  void toggleStats() { flip = !flip; }

  int32_t poll(uint64_t nowUs, StreamingProposalV1 *proposal, uint8_t *out, uint32_t capacity) {
    now = nowUs;
    if (!asks || now < waitUntil) return STREAMING_HOOK_IDLE;
    std::string request = "{\"op\":\"snapshot\"}";
    uint32_t tag = SNAPSHOT;
    if (allowed && flip) {
      flip = false; tag = VISIBILITY;
      request = "{\"op\":\"visibility\",\"revision\":" + revision + ",\"visible\":" + (visible ? "false" : "true") + "}";
    } else if (allowed && !wanted.empty() && now >= actAt) {
      request = wanted.front(); tag = ACTION;
      wanted.pop_front();
      actAt = now + 2100000; // Tsuki refuses them any faster
    }
    if (request.size() > capacity) return STREAMING_HOOK_IDLE;
    std::memcpy(out, request.data(), request.size());
    *proposal = StreamingProposalV1{};
    proposal->tag = tag; proposal->length = uint32_t(request.size());
    waitUntil = now + 35000000; // the user has 30 seconds to answer
    return STREAMING_HOOK_VIEWER;
  }
  // What Tsuki answered: a look at the stream, or nothing
  Json result(uint32_t tag, bool accepted, const uint8_t *data, size_t size) {
    waitUntil = 0;
    if (tag == ACTION) return {};
    Json reply = accepted && data ? Json::parse(std::string(reinterpret_cast<const char *>(data), size)) : Json();
    if (reply["version"].number() != 1) {
      // Refused, or Tsuki was asking something else. It doesn't show the question twice.
      if (tag == SNAPSHOT) { allowed = false; waitUntil = now + 2000000; }
      return {};
    }
    allowed = true;
    if (reply["revision"]) { revision = reply["revision"].text; visible = reply["visible"].on(); }
    return reply;
  }

private:
  enum : uint32_t { SNAPSHOT = 1, ACTION, VISIBILITY };
  std::deque<std::string> wanted;
  std::string revision = "0";
  bool flip = false;
  uint64_t now = 0, waitUntil = 0, actAt = 0;
};
