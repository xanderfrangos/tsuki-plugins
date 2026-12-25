#include "helper.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QRegularExpression>
#include <QSaveFile>
#include "shared_files.h"
#include "sdl_pads.h"
#ifdef Q_OS_LINUX
#include <dlfcn.h>
// What the functions in sdl2_calls.S jump to
extern "C" { extern __attribute__((visibility("hidden"))) void *sdl2_calls[]; }
#endif

namespace {
#ifdef _WIN32
// Tsuki's folder. The launcher runs from the UI folder inside it.
QString tsuki() {
  const QString test = qEnvironmentVariable("GAMEPAD_UI_TEST_TSUKI");
  return QDir::cleanPath(test.isEmpty() ? QCoreApplication::applicationDirPath() + "/.." : test) + "/";
}
// SDL2.dll is the stream's, one folder up from here
bool loadSdl() {
  static const bool ok = LoadLibraryExW(QDir::toNativeSeparators(tsuki() + "SDL2.dll").toStdWString().c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH) != nullptr;
  return ok;
}
QString shared() { return QDir::fromNativeSeparators(QString::fromStdWString(sharedFolder(QDir::toNativeSeparators(tsuki()).toStdWString()))); }
#else
// The stream's SDL2, so that both name controllers the same way. Tsuki's launcher
// has SDL3 loaded, which has functions with the same names. So these are looked
// up in SDL2 one by one.
bool loadSdl() {
  static const bool ok = [] {
    void *lib = dlopen(QFile::encodeName(QCoreApplication::applicationDirPath() + "/../lib/libSDL2-2.0.so.0").constData(), RTLD_NOW | RTLD_LOCAL);
    if (!lib) lib = dlopen("libSDL2-2.0.so.0", RTLD_NOW | RTLD_LOCAL);
    int at = 0;
    for (const char *name : {
#include "sdl2_names.inc"
    }) if (!lib || !(sdl2_calls[at++] = dlsym(lib, name))) return false;
    return true;
  }();
  return ok;
}
QString shared() { return QString::fromStdString(sharedFolder()); }
#endif
enum : uint32_t { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, DIRECTIONS = 15, A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000 };
const char *family(uint32_t f) { return f == PlayStationPad ? "playstation" : f == NintendoPad ? "nintendo" : f == XboxPad ? "xbox" : "standard"; }
// How it is connected, and numbers that tell two of a kind apart, as in the fork
QString details(SDL_GameController *h) {
  QStringList all;
  const char *raw = SDL_GameControllerPath(h), *serial = SDL_GameControllerGetSerial(h);
  const QString path = QString::fromUtf8(raw ? raw : "").toLower();
  const auto guid = SDL_JoystickGetGUID(SDL_GameControllerGetJoystick(h));
  const int bus = guid.data[0] | guid.data[1] << 8;
  if (bus == 5 || path.contains("bluetooth") || path.contains("bthenum") || path.contains("{00001124")) all << "Bluetooth";
  else if (path.contains("xinput")) all << "XInput";
  else if (bus == 3 || path.contains("vid_")) all << "USB";
  if (serial && *serial) all << QString::fromUtf8(serial).trimmed();
  if (const int v = SDL_GameControllerGetVendor(h)) all << QString("VID %1").arg(v, 4, 16, QChar('0')).toUpper();
  if (const int p = SDL_GameControllerGetProduct(h)) all << QString("PID %1").arg(p, 4, 16, QChar('0')).toUpper();
  return all.join(QStringLiteral(" \u00b7 "));
}
std::vector<std::string> strings(const QVariant &v) {
  std::vector<std::string> all;
  for (const QString &s : v.toStringList()) all.push_back(s.toStdString());
  return all;
}
}

struct Helper::Pads {
  SdlPads sdl;
  std::vector<Pad> now;
  std::map<uint32_t, uint32_t> held; // buttons by controller
  bool fresh = true;                 // what is held already doesn't count as pressed
  uint32_t direction = 0, repeats = 0;
  bool fromStick = false;
  Uint64 since = 0, last = 0, listed = 0;
  std::vector<std::string> order, off;
};

Helper::Helper(QObject *parent) : QObject(parent) {
  timer.setInterval(16);
  timer.setTimerType(Qt::PreciseTimer);
  connect(&timer, &QTimer::timeout, this, &Helper::poll);
}
Helper::~Helper() = default;

void Helper::setActive(bool on) { if (on != active_) { active_ = on; follow(); Q_EMIT activeChanged(); } }
void Helper::setReleased(bool on) { if (on != released_) { released_ = on; follow(); Q_EMIT releasedChanged(); } }
void Helper::setRules(const QVariantMap &rules) { if (rules != rules_) { rules_ = rules; if (pads) list(); Q_EMIT rulesChanged(); } }

void Helper::follow() {
  if (released_) { timer.stop(); pads.reset(); return; }
  if (!active_) { timer.stop(); return; }
  if (!pads && loadSdl()) {
    // Buttons by their place, as Tsuki's launcher expects
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0");
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1"); // or the launcher could no longer be asked to quit on Linux
    auto next = std::make_unique<Pads>();
    if (next->sdl.open(false)) pads = std::move(next);
    const QVariantMap saved = load("controllers");
    if (pads) { pads->order = strings(saved["order"]); pads->off = strings(saved["off"]); }
  }
  if (!pads) return;
  pads->fresh = true; pads->direction = 0;
  timer.start();
}

void Helper::poll() {
  Pads &p = *pads;
  const size_t before = p.now.size();
  std::vector<std::string> keys;
  for (const Pad &pad : p.now) keys.push_back(pad.key);
  p.now.clear();
  p.sdl.read(p.now);
  SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT); // nobody reads them
  const Uint64 ms = SDL_GetTicks64();
  bool changed = p.now.size() != before;
  for (size_t i = 0; !changed && i < before; ++i) changed = p.now[i].key != keys[i];

  uint32_t dpad = 0, stick = 0;
  static const struct { uint32_t bit; const char *name; } names[] = {
    {A, "south"}, {B, "east"}, {X, "west"}, {Y, "north"}, {L1, "l"}, {R1, "r"}, {START, "start"},
    {UP, "up"}, {DOWN, "down"}, {LEFT, "left"}, {RIGHT, "right"}};
  struct Press { const char *family, *button; QString id; };
  std::vector<Press> presses;
  std::map<uint32_t, uint32_t> held;
  uint32_t lead = 0;
  for (const Pad &pad : p.now) {
    const uint32_t down = pad.state.buttons;
    const auto was = p.held.find(pad.device);
    held[pad.device] = down;
    dpad |= down & DIRECTIONS;
    // One direction from the stick. It has to come back further than it went out, so it doesn't flicker.
    const int x = pad.state.lx, y = pad.state.ly, reach = p.fromStick ? 12000 : 20000;
    const uint32_t to = std::abs(y) >= std::abs(x) ? (y > reach ? UP : y < -reach ? DOWN : 0u) : (x > reach ? RIGHT : x < -reach ? LEFT : 0u);
    if (to && !stick) { stick = to; lead = pad.device; }
    if (p.fresh || was == p.held.end()) continue;
    const uint32_t edges = down & ~was->second;
    if (edges) presses.push_back({nullptr, nullptr, QString::fromStdString(pad.key)});
    for (const auto &n : names) if (edges & n.bit) {
      if (n.bit & DIRECTIONS) { p.direction = n.bit; p.fromStick = false; p.since = p.last = ms; p.repeats = 0; }
      presses.push_back({family(pad.family), n.name, {}});
    }
  }
  p.held = held;
  // Holding a direction repeats, slowly at first. The fork's timing.
  if (p.direction && !p.fromStick && !(dpad & p.direction)) p.direction = 0;
  if (!p.fresh && (!p.direction || p.fromStick) && stick != p.direction) {
    p.direction = stick; p.fromStick = stick != 0; p.since = p.last = ms; p.repeats = 0;
    for (const Pad &pad : p.now) if (stick && pad.device == lead) for (const auto &n : names) if (n.bit == stick) presses.push_back({family(pad.family), n.name, {}});
  } else if (p.direction && ms - p.since >= 400 && ms - p.last >= std::max<uint32_t>(50, 100 - std::min(p.repeats, 5u) * 10)) {
    p.last = ms; ++p.repeats;
    for (const auto &n : names) if (n.bit == p.direction) presses.push_back({"", n.name, {}});
  }
  p.fresh = false;
  if (changed || ms - p.listed > 5000) list(); // the battery changes on its own
  // What a press does can close or release this
  const QPointer<Helper> alive(this);
  for (const Press &press : presses) {
    if (!alive || !pads || !timer.isActive()) return;
    if (press.button) Q_EMIT pressed(QString::fromLatin1(press.family), QString::fromLatin1(press.button), !*press.family);
    else Q_EMIT used(press.id);
  }
}

void Helper::list() {
  Pads &p = *pads;
  p.listed = SDL_GetTicks64();
  // The same rules as in a stream that starts now
  Players players;
  const QString who = rules_["order"].toString(), out = rules_["leave_out"].toString();
  players.merge = rules_["players"].toString() == "All play as player one";
  players.order = who == "First connected first" ? Players::FirstConnected : who == "First to press a button" ? Players::FirstPressed : Players::OthersBeforeXbox;
  players.leaveOut = out == "Xbox, while another kind is connected" ? Players::SpareXbox : out == "Xbox" ? Players::AllXbox : out == "PlayStation" ? Players::AllPlayStation : out == "Nintendo" ? Players::AllNintendo : Players::Nobody;
  players.listed = p.order; players.off = p.off;
  players.update(p.now);
  std::vector<const Pad *> pads;
  for (const Pad &pad : p.now) pads.push_back(&pad);
  std::stable_sort(pads.begin(), pads.end(), [&](const Pad *a, const Pad *b) { return players.place(*a) < players.place(*b); });
  QVariantList all;
  for (size_t i = 0; i < pads.size(); ++i) {
    const Pad &pad = *pads[i];
    const bool off = std::find(p.off.begin(), p.off.end(), pad.key) != p.off.end(), left = players.leftOut(p.now, pad.device);
    int number = players.merge && !left ? 1 : 0;
    for (int n = 0; !players.merge && n < Players::MAX; ++n) if (players.device(n) == pad.device) number = n + 1;
    SDL_GameController *h = p.sdl.handle(pad.device);
    // -1 unknown, 0 empty, 1 low, 2 medium, 3 full, 4 wired
    all.append(QVariantMap{{"id", QString::fromStdString(pad.key)}, {"name", QString::fromStdString(pad.name)}, {"family", family(pad.family)}, {"details", h ? details(h) : QString()},
      {"enabled", !off}, {"leftOut", left && !off}, {"player", number}, {"canMoveUp", players.order != Players::FirstPressed && i > 0},
      {"canMoveDown", players.order != Players::FirstPressed && i + 1 < pads.size()}, {"canIdentify", h && SDL_GameControllerHasRumble(h)},
      {"battery", h ? int(SDL_JoystickCurrentPowerLevel(SDL_GameControllerGetJoystick(h))) : -1}});
  }
  if (all != controllers_) { controllers_ = all; Q_EMIT controllersChanged(); }
}

void Helper::send(QWindow *window, int key, bool repeat) {
  if (!window || !key) return;
  const QPointer<QObject> origin(window->property("activeFocusItem").value<QObject *>());
  const QPointer<QWindow> to(window);
  QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, QString(), repeat);
  QCoreApplication::sendEvent(window, &press);
  // A release must not reach a control that only got the focus through the press
  if (!to || !origin || origin != to->property("activeFocusItem").value<QObject *>()) return;
  QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier, QString(), repeat);
  QCoreApplication::sendEvent(to, &release);
}

void Helper::setEnabled(const QString &id, bool on) {
  if (!pads) return;
  const std::string key = id.toStdString();
  pads->off.erase(std::remove(pads->off.begin(), pads->off.end(), key), pads->off.end());
  if (!on) pads->off.push_back(key);
  move({}, 0);
}
void Helper::move(const QString &id, int by) {
  if (!pads) return;
  auto &order = pads->order;
  QStringList shown;
  for (const QVariant &c : std::as_const(controllers_)) shown << c.toMap()["id"].toString();
  const qsizetype at = shown.indexOf(id), to = at + by;
  if (at >= 0 && to >= 0 && to < shown.size() && to != at) {
    for (const QString &one : std::as_const(shown)) if (std::find(order.begin(), order.end(), one.toStdString()) == order.end()) order.push_back(one.toStdString());
    // Controllers that aren't connected keep their places
    std::iter_swap(std::find(order.begin(), order.end(), shown[at].toStdString()), std::find(order.begin(), order.end(), shown[to].toStdString()));
  }
  const auto list = [](const std::vector<std::string> &from) { QStringList all; for (const auto &s : from) all << QString::fromStdString(s); return all; };
  save("controllers", {{"order", list(pads->order)}, {"off", list(pads->off)}});
  this->list();
}
void Helper::rumble(const QString &id) {
  if (pads) for (const Pad &pad : pads->now) if (pad.key == id.toStdString()) pads->sdl.rumble(pad.device, 0xc000, 0xc000, 200);
}
void Helper::identify(const QString &id) { // twice, so it stands out from a game's rumble
  rumble(id);
  QTimer::singleShot(350, this, [this, id] { rumble(id); });
}

QString Helper::file(const QString &name) const {
  static const QRegularExpression plain("\\A[a-z]+\\z");
  const QString folder = shared();
  return folder.isEmpty() || !plain.match(name).hasMatch() ? QString() : folder + name + ".json";
}
QVariantMap Helper::load(const QString &name) const {
  QFile f(file(name));
  return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.read(1 << 20)).object().toVariantMap() : QVariantMap();
}
bool Helper::save(const QString &name, const QVariantMap &what) const {
  const QString path = file(name);
  QSaveFile f(path);
  if (path.isEmpty() || !QDir().mkpath(QFileInfo(path).path()) || !f.open(QIODevice::WriteOnly)) return false;
  f.write(QJsonDocument(QJsonObject::fromVariantMap(what)).toJson());
  return f.commit();
}

void Helper::announce(const QVariantMap &stream) {
  const QString path = file("answer");
  QFile::remove(path);
  QVariantMap note = stream;
  if (!path.isEmpty() && QDir().mkpath(QFileInfo(path).path())) note["answer"] = QDir::toNativeSeparators(path);
  qputenv("TSUKI_GAMEPAD_UI_STREAM", QJsonDocument(QJsonObject::fromVariantMap(note)).toJson(QJsonDocument::Compact));
}
QVariantMap Helper::answer() {
  qunsetenv("TSUKI_GAMEPAD_UI_STREAM");
  const QVariantMap wants = load("answer");
  QFile::remove(file("answer"));
  return wants;
}
