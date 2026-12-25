// Steam Controller (2026) over USB, the wireless puck or Bluetooth, with the
// fork's driver. Its threads report here, and Tsuki's viewer thread reads.
#pragma once
#include <cstring>
#include <map>
#include <mutex>
#include "players.h"
#include "provider_extensions.h"
#include "sdl_pads.h"
#include "steamcontrollersdl.h"

class SteamPads : public SteamControllerLink::Listener {
public:
  // Finds the link to send rumble to. The driver's own list, or a test's.
  std::function<std::shared_ptr<SteamControllerLink>(int)> find;

  void open(const SteamControllerConfig &config) {
    runner.reset(new SteamControllerRunner(config, 500, this));
    find = [this](int id) { return runner->manager().find(id); };
    // Tsuki tells the host which players exist when the stream starts, so give
    // a controller that is plugged in a moment to answer.
    if (!present()) return;
    // One that is on reports every few milliseconds. A puck alone never does.
    for (int waited = 0, opened = 0; waited < 500 && opened < 80 && !any(); waited += 10) {
      SDL_Delay(10);
      if (!runner->manager().links().empty()) opened += 10;
    }
  }
  void close() { runner.reset(); }
  ~SteamPads() override { close(); }

  void read(std::vector<Pad> &out) {
    std::lock_guard<std::mutex> hold(lock);
    for (auto &item : links) out.push_back(item.second.pad);
  }
  bool details(uint32_t device, M7PadDetailsV2 &d) {
    std::lock_guard<std::mutex> hold(lock);
    const Link *l = by(device);
    if (!l) return false;
    d.device = device;
    d.buttons = SteamControllerCore::supportedButtonFlags();
    // Battery and analog triggers go another way in Tsuki, which refuses them here.
    d.capabilities = uint16_t(l->can & ~(LI_CCAP_ANALOG_TRIGGERS | LI_CCAP_BATTERY_STATE | LI_CCAP_STEAM_SETTINGS | (l->hasAttributes ? 0 : LI_CCAP_STEAM_ATTRIBUTES)));
    d.fingers = l->fingers[0];
    std::memcpy(d.contact, l->contact[0], sizeof(d.contact));
    d.motion = l->motion;
    std::memcpy(d.sensor, l->sensor, sizeof(d.sensor));
    return true;
  }
  bool surface(uint32_t device, M7SurfaceV1 &s) {
    std::lock_guard<std::mutex> hold(lock);
    const Link *l = by(device);
    if (!l || !(l->can & LI_CCAP_DUAL_TOUCHPAD)) return false;
    s.fingers = l->fingers[1];
    std::memcpy(s.contact, l->contact[1], sizeof(s.contact));
    return true;
  }
  bool battery(uint32_t device, uint8_t &state, uint8_t &percent) {
    std::lock_guard<std::mutex> hold(lock);
    const Link *l = by(device);
    if (!l || !l->hasBattery) return false;
    state = l->charge; percent = l->percent;
    return true;
  }
  int32_t attributes(uint32_t device, uint8_t *out, uint32_t capacity) {
    std::lock_guard<std::mutex> hold(lock);
    const Link *l = by(device);
    if (!l || !l->hasAttributes || capacity != sizeof(l->attributes)) return 0;
    std::memcpy(out, &l->attributes, sizeof(l->attributes));
    return int32_t(sizeof(l->attributes));
  }

  // Never called with our lock held: the link takes its lock first, then ours.
  void rumble(uint32_t device, uint16_t low, uint16_t high) { if (auto l = link(device)) l->rumble(low, high, SteamController::nowMs()); }
  void haptic(uint32_t device, const uint8_t *report, int bytes) { if (auto l = link(device)) l->steamHaptic(report, bytes, SteamController::nowMs()); }
  void rate(uint32_t device, int kind, uint16_t hz) { if (auto l = link(device)) l->setMotionRate(uint8_t(kind + 1), hz); }

  void linkConnected(SteamControllerLink &l, int generation) override {
    std::lock_guard<std::mutex> hold(lock);
    Link &entry = links[l.id()];
    entry = Link();
    entry.generation = generation;
    entry.can = l.capabilities();
    // A new device per connection, so Tsuki drops held touches and rumble.
    entry.pad.device = uint32_t(++connections) * 2;
    entry.pad.key = "steam/" + l.name();
    entry.pad.name = std::string("Steam Controller, ") + l.transportName();
    entry.pad.family = SteamPad;
  }
  void linkDisconnected(SteamControllerLink &l, int) override {
    std::lock_guard<std::mutex> hold(lock);
    links.erase(l.id());
  }
  void linkState(SteamControllerLink &l, int generation, int buttons, uint8_t lt, uint8_t rt, short lx, short ly, short rx, short ry) override {
    std::lock_guard<std::mutex> hold(lock);
    if (Link *e = current(l, generation)) e->pad.state = {uint32_t(buttons), lt, rt, lx, ly, rx, ry};
  }
  void linkTouch(SteamControllerLink &l, int generation, uint8_t pad, uint8_t event, uint32_t finger, float x, float y, float pressure) override {
    std::lock_guard<std::mutex> hold(lock);
    Link *e = current(l, generation);
    if (!e || pad > 1 || finger > 1) return;
    if (event == LI_TOUCH_EVENT_DOWN || event == LI_TOUCH_EVENT_MOVE) {
      const float at[3] = {x, y, pressure};
      for (int i = 0; i < 3; ++i) e->contact[pad][finger][i] = std::clamp(at[i], 0.0f, 1.0f);
      e->fingers[pad] |= uint8_t(1 << finger);
    } else {
      e->fingers[pad] &= uint8_t(~(1 << finger));
      std::fill(e->contact[pad][finger], e->contact[pad][finger] + 3, 0.0f);
    }
  }
  void linkMotion(SteamControllerLink &l, int generation, uint8_t kind, float x, float y, float z) override {
    std::lock_guard<std::mutex> hold(lock);
    Link *e = current(l, generation);
    if (!e || kind < 1 || kind > 2 || !std::isfinite(x + y + z)) return;
    e->sensor[kind - 1][0] = x; e->sensor[kind - 1][1] = y; e->sensor[kind - 1][2] = z;
    e->motion |= uint8_t(1 << (kind - 1));
  }
  void linkBattery(SteamControllerLink &l, int generation, uint8_t state, uint8_t percent) override {
    std::lock_guard<std::mutex> hold(lock);
    Link *e = current(l, generation);
    if (!e || state > 5 || (percent > 100 && percent != 255)) return;
    e->charge = state; e->percent = percent; e->hasBattery = true;
  }
  void linkAttributes(SteamControllerLink &l, int generation, const SteamControllerAttributes &a) override {
    std::lock_guard<std::mutex> hold(lock);
    if (Link *e = current(l, generation)) { e->attributes = a.toLi(); e->hasAttributes = true; }
  }

private:
  struct Link {
    int generation = 0;
    Pad pad;
    uint16_t can = 0;
    uint8_t fingers[2] = {0, 0}, motion = 0, charge = 0, percent = 255;
    float contact[2][2][3] = {}, sensor[2][3] = {};
    bool hasBattery = false, hasAttributes = false;
    LI_STEAM_CONTROLLER_ATTRIBUTES attributes{};
  };
  std::mutex lock;
  std::map<int, Link> links;
  int connections = 0;
  std::unique_ptr<SteamControllerRunner> runner;

  static bool present() {
    bool found = false;
    SDL_hid_device_info *list = SDL_hid_enumerate(SteamController::VENDOR_VALVE, 0);
    for (auto *d = list; d; d = d->next)
      found |= d->product_id == SteamController::PRODUCT_WIRED || d->product_id == SteamController::PRODUCT_BLE || d->product_id == SteamController::PRODUCT_PUCK;
    SDL_hid_free_enumeration(list);
    return found;
  }
  bool any() { std::lock_guard<std::mutex> hold(lock); return !links.empty(); }
  Link *current(SteamControllerLink &l, int generation) {
    auto it = links.find(l.id());
    return it != links.end() && it->second.generation == generation ? &it->second : nullptr;
  }
  Link *by(uint32_t device) {
    for (auto &item : links) if (item.second.pad.device == device) return &item.second;
    return nullptr;
  }
  std::shared_ptr<SteamControllerLink> link(uint32_t device) {
    int id = -1;
    { std::lock_guard<std::mutex> hold(lock); for (auto &item : links) if (item.second.pad.device == device) id = item.first; }
    return id >= 0 && find ? find(id) : nullptr;
  }
};
