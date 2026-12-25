// Who is player one, who stays, and what happens when controllers come and go.
#include "../players.h"
#include "check.h"

static Pad pad(uint32_t device, uint32_t family, const char *key, uint32_t buttons = 0, int16_t lx = 0, int16_t ly = 0) {
  Pad p; p.device = device; p.family = family; p.key = key; p.state.buttons = buttons; p.state.lx = lx; p.state.ly = ly;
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
    Players p; p.order = Players::FirstConnected;
    p.update({xbox, sony});
    check(p.device(0) == 1 && p.device(1) == 3, "first connected first");
  }
  {
    Players p; p.order = Players::FirstPressed;
    p.update({xbox, sony});
    check(p.count == 0, "nobody plays before a button is pressed");
    p.update({xbox, pad(3, PlayStationPad, "sony", 0x1000)});
    p.update({pad(1, XboxPad, "xbox", 0, 20000), sony});
    check(p.device(0) == 3 && p.device(1) == 1 && p.count == 2, "places go in the order of the first press");
  }
  {
    Players p; p.leaveOut = Players::SpareXbox;
    p.update({xbox});
    check(p.device(0) == 1, "a handheld's own controls work alone");
    p.update({xbox, sony});
    check(p.device(0) == 3 && p.count == 1, "and make way for another controller");
    p.update({xbox});
    check(p.device(0) == 1, "and come back after it");
    p.leaveOut = Players::AllXbox; p.update({xbox, sony});
    check(p.device(0) == 3 && p.count == 1, "leaving out one kind");
  }
  {
    Players p; p.listed = {"xbox", "nintendo", "gone"};
    p.update({sony, nintendo, xbox});
    check(p.device(0) == 1 && p.device(1) == 5 && p.device(2) == 3, "the Gamepad UI's order goes first, and others follow");
    Players q; q.listed = {"nintendo"}; q.off = {"sony"};
    q.update({xbox, sony, nintendo});
    check(q.count == 2 && q.device(0) == 5 && q.device(1) == 1 && q.leftOut({xbox, sony, nintendo}, 3), "a controller turned off there stays out");
    q.leaveOut = Players::SpareXbox;
    q = Players(); q.off = {"sony"}; q.leaveOut = Players::SpareXbox;
    q.update({xbox, sony});
    check(q.count == 1 && q.device(0) == 1, "and doesn't count as another controller");
  }
  {
    Players p; p.merge = true;
    p.update({pad(1, XboxPad, "xbox", 0x1000, 30000, 0), pad(3, PlayStationPad, "sony", 0x2000, 3000, -4000)});
    check(p.count == 1 && p.out[0].state.buttons == 0x3000, "merged buttons add up");
    check(p.out[0].state.lx == 30000 && p.out[0].state.ly == 0, "the stick pushed further wins as a whole");
    check(p.out[0].family == PlayStationPad, "merged, the kind is that of the first controller");
    p.update({xbox, pad(3, PlayStationPad, "sony", 0x2000)});
    check(p.device(0) == 3 && p.device(1) == 0, "rumble goes to the controller in use");
    p.update({xbox, sony});
    check(p.device(0) == 3, "and stays there while nothing is pressed");
    p.update({pad(1, XboxPad, "xbox", 1), sony});
    check(p.device(0) == 1, "and moves with the player");
    p.update({sony});
    check(p.device(0) == 3 && p.count == 1, "and moves on when that controller is gone");
    p.update({pad(1, XboxPad, "xbox", START | BACK), pad(3, PlayStationPad, "sony", L1 | R1)});
    check((p.out[0].state.buttons & CHORD) != CHORD, "two halves of the disconnect chord don't disconnect");
    p.update({pad(1, XboxPad, "xbox", CHORD), sony});
    check((p.out[0].state.buttons & CHORD) == CHORD, "one person holding it does");
  }
  {
    Players p;
    std::vector<Pad> many;
    for (uint32_t i = 0; i < 20; ++i) many.push_back(pad(i * 2 + 1, XboxPad, ("p" + std::to_string(i)).c_str()));
    p.update(many);
    check(p.count == 16 && p.device(15) == 31, "sixteen players at most");
  }
  return finish("players");
}
