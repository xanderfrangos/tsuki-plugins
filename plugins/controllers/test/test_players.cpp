// Who is player one, who stays, and what happens when controllers come and go.
#include "../players.h"
#include "check.h"

static Pad pad(uint32_t device, uint32_t family, const char *key) {
  Pad p; p.device = device; p.family = family; p.key = key;
  return p;
}

int main() {
  const Pad xbox = pad(1, XboxPad, "xbox"), sony = pad(3, PlayStationPad, "sony"), nintendo = pad(5, NintendoPad, "nintendo");
  {
    Players p;
    p.update({});
    check(p.count == 0, "nothing connected reports nothing");
    p.update({xbox, sony, nintendo});
    check(p.count == 3 && p.device(0) == 3 && p.device(1) == 5 && p.device(2) == 1, "PlayStation and Nintendo go before Xbox");
    p.update({xbox, nintendo});
    check(p.count == 3 && p.device(0) == 0 && p.device(1) == 5 && p.device(2) == 1, "nobody moves up when player one unplugs");
    check(p.out[0].family == PlayStationPad && p.out[0].state.buttons == 0, "the empty place is neutral and keeps its kind");
    p.update({xbox, nintendo, pad(9, PlayStationPad, "sony")});
    check(p.device(0) == 9, "a controller comes back to its place");
    p.update({xbox});
    p.update({xbox, pad(11, UnknownPad, "new")});
    check(p.device(0) == 11 && p.count == 3, "a new controller takes the first empty place");
    p.update({xbox, pad(11, UnknownPad, "new"), pad(13, NintendoPad, "nintendo")});
    check(p.device(1) == 13, "the other place is still kept");
  }
  {
    Players p; p.listed = {"xbox", "nintendo", "gone"};
    p.update({sony, nintendo, xbox});
    check(p.device(0) == 1 && p.device(1) == 5 && p.device(2) == 3, "the Gamepad UI's order goes first, and others follow");
    Players q; q.listed = {"nintendo"}; q.off = {"sony"};
    q.update({xbox, sony, nintendo});
    check(q.count == 2 && q.device(0) == 5 && q.device(1) == 1, "a controller turned off there stays out");
  }
  {
    Players p;
    std::vector<Pad> many;
    for (uint32_t i = 0; i < 20; ++i) many.push_back(pad(i * 2 + 1, XboxPad, ("p" + std::to_string(i)).c_str()));
    p.update(many);
    check(p.count == 16 && p.device(15) == 31, "sixteen players at most");
  }
  {
    Players p; p.asGiven = true;
    p.update({xbox, sony});
    check(p.device(0) == 1 && p.device(1) == 3, "in Tsuki's sandbox they come in the right order already");
  }
  return finish("players");
}
