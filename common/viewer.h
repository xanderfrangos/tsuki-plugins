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
  // Something to do, one thing at a time. Tsuki may ask the user about it first. Returns
  // whether Tsuki will hear of it. Nothing is ever sent a second time.
  bool ask(const std::string &request) {
    if (!allowed || busy()) return false;
    wanted = request;
    return true;
  }
  bool busy() const { return !wanted.empty() || sent || now < leavingUntil; }
  // How that went, once. Refused: nothing was changed. Unsure: nobody answered in time, or not
  // clearly. Accepted: Tsuki ends the stream now, and may connect again. Saved: for the next
  // stream, and maybe for this one. Applied: for this one as well.
  enum class Went { Nowhere, Refused, Unsure, Accepted, Saved, Applied };
  Went finished() { const Went how = went; went = Went::Nowhere; return how; }
  void toggleStats() { flip = !flip; }

  int32_t poll(uint64_t nowUs, StreamingProposalV1 *proposal, uint8_t *out, uint32_t capacity) {
    now = nowUs;
    if (!asks || now < waitUntil) return STREAMING_HOOK_IDLE;
    if (sent) { // it is over, or there never was an answer
      sent = false;
      went = reply == Went::Refused && now >= sentAt + 28000000 ? Went::Unsure : reply; // Tsuki refuses it when the user takes too long
      if (went == Went::Accepted) leavingUntil = now + 10000000;
    }
    std::string request = "{\"op\":\"snapshot\"}";
    uint32_t tag = SNAPSHOT;
    if (allowed && flip) {
      flip = false; tag = VISIBILITY;
      request = "{\"op\":\"visibility\",\"revision\":" + revision + ",\"visible\":" + (visible ? "false" : "true") + "}";
    } else if (allowed && !wanted.empty() && now >= actAt) {
      request.swap(wanted); tag = ACTION;
      wanted.clear();
      actAt = now + 2100000; // Tsuki refuses them any faster
      sent = true; sentAt = now; reply = Went::Refused;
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
    Json got = accepted && data ? Json::parse(std::string(reinterpret_cast<const char *>(data), size)) : Json();
    if (tag == ACTION) { // the next poll knows how long it took
      reply = !accepted ? Went::Refused : got["saved"].on() ? got["confirmed_live"].on() ? Went::Applied : Went::Saved : got["accepted"].on() ? Went::Accepted : Went::Unsure;
      return {};
    }
    if (got["version"].number() != 1) {
      // Refused, or Tsuki was asking something else. It doesn't show the question twice.
      if (tag == SNAPSHOT) {
        allowed = flip = false; waitUntil = now + 2000000;
        if (!wanted.empty()) { wanted.clear(); went = Went::Refused; }
      }
      return {};
    }
    allowed = true;
    if (got["revision"]) { revision = got["revision"].text; visible = got["visible"].on(); }
    return got;
  }

private:
  enum : uint32_t { SNAPSHOT = 1, ACTION, VISIBILITY };
  std::string wanted, revision = "0";
  bool flip = false, sent = false;
  Went went = Went::Nowhere, reply = Went::Refused;
  uint64_t now = 0, waitUntil = 0, actAt = 0, sentAt = 0, leavingUntil = 0;
};
