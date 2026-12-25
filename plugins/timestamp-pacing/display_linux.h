#pragma once
// What the display is doing on Linux, asked once per frame on the presenter
// thread without ever waiting for an answer:
//   - Gamescope's settings, which Steam's quick access menu can change at any
//     time. The fork found where they are and which ones can be trusted, see
//     gamescopedisplaystate.h there.
//   - when the screen last refreshed, from the graphics driver. The fork gets
//     that from the frames it shows itself. Here Tsuki owns those, and doesn't
//     pass it on under X11.
// Either can be missing. Then the times are kept without lining up with refreshes.
#include <dlfcn.h>
#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include <xcb/xcb.h>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

class Gamescope {
public:
  struct State {
    bool valid = false;
    uint32_t refreshHz = 0; // 0: not reported
    bool vrr = false, limited = false, tearing = false;
  };
  static bool running() { const char *name = std::getenv("GAMESCOPE_WAYLAND_DISPLAY"); return name && *name; }

  // Connects to Gamescope's first X server, where Steam and Gamescope keep these.
  // Games run on another one, which has none of them.
  bool open() {
    if (!load()) return false;
    xcb_connection_t *own = connect(nullptr);
    if (!own) return false;
    const Server us = identify(own);
    if (!us.gamescope || !us.number) { server = own; return watch(); }
    for (int n = 0; n <= 32 && !server; ++n) {
      char name[16];
      std::snprintf(name, sizeof name, ":%d", n);
      xcb_connection_t *other = connect(name);
      if (!other) continue;
      const Server it = identify(other);
      if (it.gamescope && it.pid == us.pid && !it.number) server = other; else x.disconnect(other);
    }
    x.disconnect(own);
    return server && watch();
  }
  ~Gamescope() { close(); }

  // The newest answers. Asks again when the last ones are a quarter second old.
  const State &read(uint64_t nowUs) {
    if (!server) return state;
    if (x.has_error(server)) { close(); state = {}; return state; }
    if (asked) {
      for (; answered < Count; ++answered) {
        void *reply = nullptr;
        xcb_generic_error_t *error = nullptr;
        if (!x.poll_for_reply(server, cookies[answered], &reply, &error)) break;
        fresh[answered] = value(static_cast<xcb_get_property_reply_t *>(reply));
        std::free(reply); std::free(error);
      }
      if (answered == Count) {
        state = {true, fresh[Refresh], fresh[Vrr] != 0, fresh[Limiter] != 0, fresh[Tearing] != 0};
        asked = false;
      }
    } else if (nowUs >= askAtUs) {
      askAtUs = nowUs + 250000;
      for (int i = 0; i < Count; ++i) cookies[i] = ask(server, atoms[i]).sequence;
      x.flush(server);
      asked = true; answered = 0;
    }
    return state;
  }

private:
  enum { Refresh, Vrr, Limiter, Tearing, Count };
  struct Server { bool gamescope; uint32_t pid, number; };
  // The system's libxcb, only on PCs that have it. Unlike Xlib, it never ends
  // the program when a connection breaks.
  struct {
    decltype(&xcb_connect) connect;
    decltype(&xcb_disconnect) disconnect;
    decltype(&xcb_connection_has_error) has_error;
    decltype(&xcb_get_setup) get_setup;
    decltype(&xcb_setup_roots_iterator) setup_roots_iterator;
    decltype(&xcb_intern_atom) intern_atom;
    decltype(&xcb_intern_atom_reply) intern_atom_reply;
    decltype(&xcb_get_property) get_property;
    decltype(&xcb_get_property_reply) get_property_reply;
    decltype(&xcb_get_property_value) get_property_value;
    decltype(&xcb_get_property_value_length) get_property_value_length;
    decltype(&xcb_flush) flush;
    int (*poll_for_reply)(xcb_connection_t *, unsigned int, void **, xcb_generic_error_t **);
  } x{};
  xcb_connection_t *server = nullptr;
  xcb_atom_t atoms[Count]{};
  unsigned cookies[Count]{};
  uint32_t fresh[Count]{};
  int answered = 0;
  bool asked = false;
  uint64_t askAtUs = 0;
  State state;

  bool load() {
    void *lib = dlopen("libxcb.so.1", RTLD_NOW | RTLD_LOCAL); // stays loaded, SDL uses it too
    if (!lib) return false;
    bool all = true;
    const auto find = [&](auto &function, const char *name) {
      function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(dlsym(lib, name));
      all &= function != nullptr;
    };
    find(x.connect, "xcb_connect"); find(x.disconnect, "xcb_disconnect"); find(x.has_error, "xcb_connection_has_error");
    find(x.get_setup, "xcb_get_setup"); find(x.setup_roots_iterator, "xcb_setup_roots_iterator");
    find(x.intern_atom, "xcb_intern_atom"); find(x.intern_atom_reply, "xcb_intern_atom_reply");
    find(x.get_property, "xcb_get_property"); find(x.get_property_reply, "xcb_get_property_reply");
    find(x.get_property_value, "xcb_get_property_value"); find(x.get_property_value_length, "xcb_get_property_value_length");
    find(x.flush, "xcb_flush"); find(x.poll_for_reply, "xcb_poll_for_reply");
    return all;
  }
  void close() { if (server) x.disconnect(server); server = nullptr; asked = false; }
  xcb_connection_t *connect(const char *name) {
    xcb_connection_t *c = x.connect(name, nullptr);
    if (c && x.has_error(c)) { x.disconnect(c); c = nullptr; }
    return c;
  }
  xcb_atom_t atom(xcb_connection_t *c, const char *name) {
    xcb_intern_atom_reply_t *r = x.intern_atom_reply(c, x.intern_atom(c, 0, uint16_t(std::strlen(name)), name), nullptr);
    const xcb_atom_t found = r ? r->atom : xcb_atom_t(XCB_ATOM_NONE);
    std::free(r);
    return found;
  }
  xcb_get_property_cookie_t ask(xcb_connection_t *c, xcb_atom_t which) {
    return x.get_property(c, 0, x.setup_roots_iterator(x.get_setup(c)).data->root, which, XCB_ATOM_CARDINAL, 0, 1);
  }
  uint32_t value(xcb_get_property_reply_t *r, bool *found = nullptr) { // one that is missing counts as 0, as in Gamescope
    const bool there = r && r->type == XCB_ATOM_CARDINAL && r->format == 32 && x.get_property_value_length(r) == 4;
    if (found) *found = there;
    return there ? *static_cast<const uint32_t *>(x.get_property_value(r)) : 0;
  }
  Server identify(xcb_connection_t *c) {
    const auto one = [&](const char *name, uint32_t &to) {
      xcb_get_property_reply_t *r = x.get_property_reply(c, ask(c, atom(c, name)), nullptr);
      bool found;
      to = value(r, &found);
      std::free(r);
      return found;
    };
    Server s{};
    s.gamescope = one("GAMESCOPE_PID", s.pid);
    s.gamescope = one("GAMESCOPE_XWAYLAND_SERVER_ID", s.number) && s.gamescope;
    return s;
  }
  bool watch() {
    const char *const names[Count] = {"GAMESCOPE_DISPLAY_REFRESH_RATE_FEEDBACK", "GAMESCOPE_VRR_FEEDBACK", "GAMESCOPE_LIMITER_FEEDBACK", "GAMESCOPE_ALLOW_TEARING"};
    for (int i = 0; i < Count; ++i) atoms[i] = atom(server, names[i]);
    if (!x.has_error(server)) return true;
    close();
    return false;
  }
};

// When the screen refreshed. Only reads from the graphics driver. Times come back
// on the clock that nowUs is from. Tsuki's starts at 0 with the program, and
// unlike the driver's, isn't adjusted to the time from the network.
class Screen {
public:
  struct Refresh { bool valid = false; uint64_t atUs = 0, number = 0; };
  ~Screen() { close(); }

  // hz picks the screen when more than one is on, and 0 means unknown
  Refresh last(uint64_t nowUs, uint32_t hz) {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    const int64_t apart = int64_t(t.tv_sec) * 1000000 + t.tv_nsec / 1000 - int64_t(nowUs);
    // Some time has passed since the caller looked at its clock. The smallest
    // difference is the closest. It may grow a little, since clocks drift.
    ahead = known ? std::min(apart, ahead + 5) : apart;
    known = true;
    if (nowUs >= lookAtUs || hz != wanted) { lookAtUs = nowUs + 1000000; wanted = hz; find(); }
    if (device < 0 || !crtc) return {};
    drm_crtc_get_sequence q{};
    q.crtc_id = crtc;
    if (command(DRM_IOCTL_CRTC_GET_SEQUENCE, &q) || !q.sequence_ns) { crtc = 0; return {}; }
    const int64_t atUs = int64_t(q.sequence_ns) / 1000 - ahead;
    return {atUs > 0, uint64_t(atUs), q.sequence};
  }
  double periodUs() const { return crtc ? period : 0; } // exact, such as 8333.75
  uint32_t id() const { return crtc; }

private:
  int device = -1;
  uint32_t crtc = 0, wanted = 0;
  double period = 0;
  uint64_t lookAtUs = 0;
  int64_t ahead = 0; // the driver's clock, of the caller's
  bool known = false;

  void close() { if (device >= 0) ::close(device); device = -1; crtc = 0; }
  int command(unsigned long request, void *what) const {
    int r;
    do r = ioctl(device, request, what); while (r < 0 && (errno == EINTR || errno == EAGAIN));
    return r;
  }
  // The refresh periods of the screens that are on
  struct On { uint32_t crtc; double period; };
  std::vector<On> screens() const {
    std::vector<On> on;
    drm_mode_card_res r{};
    if (command(DRM_IOCTL_MODE_GETRESOURCES, &r) || !r.count_crtcs || r.count_crtcs > 64) return on;
    std::vector<uint32_t> ids(r.count_crtcs);
    drm_mode_card_res again{};
    again.crtc_id_ptr = uint64_t(uintptr_t(ids.data()));
    again.count_crtcs = r.count_crtcs;
    if (command(DRM_IOCTL_MODE_GETRESOURCES, &again)) return on;
    for (uint32_t id : ids) {
      drm_mode_crtc c{};
      c.crtc_id = id;
      if (command(DRM_IOCTL_MODE_GETCRTC, &c) || !c.mode_valid || !c.mode.clock || !c.mode.htotal || !c.mode.vtotal) continue;
      double lines = double(c.mode.htotal) * c.mode.vtotal;
      if (c.mode.flags & DRM_MODE_FLAG_INTERLACE) lines /= 2;
      if (c.mode.flags & DRM_MODE_FLAG_DBLSCAN) lines *= 2;
      on.push_back({id, lines * 1000 / c.mode.clock});
    }
    return on;
  }
  void find() {
    const auto pick = [&] {
      const auto on = screens();
      const On *best = nullptr;
      int fits = 0;
      for (const On &s : on) if (!wanted || std::fabs(1e6 / s.period - wanted) < 1) { best = &s; ++fits; }
      // With two that fit there is no telling which one shows the stream
      if (fits != 1) return false;
      crtc = best->crtc; period = best->period;
      return true;
    };
    if (device >= 0) { if (!pick()) crtc = 0; return; }
    for (int n = 0; n < 8; ++n) {
      char path[32];
      std::snprintf(path, sizeof path, "/dev/dri/card%d", n);
      device = ::open(path, O_RDWR | O_CLOEXEC | O_NONBLOCK);
      if (device < 0) continue;
      // Whoever opens this first while nobody controls the screen gets that
      // role. Give it back at once, so the desktop never has to go without.
      ioctl(device, DRM_IOCTL_DROP_MASTER, 0);
      if (pick()) return;
      close();
    }
  }
};
