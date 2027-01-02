// Loads the finished helper the way the launcher does and uses it with SDL's
// virtual controllers. Arguments: the folder for QML imports, and Tsuki's.
#include <QGuiApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QTemporaryDir>
#include <QWindow>
#include <set>
#include "sdl_pads.h"
#include "check.h"

struct Virtual { // as in test_controllers.cpp, but only what a menu needs
  int index; SDL_Joystick *stick;
  Virtual(const char *name, Uint16 vendor, Uint16 product) {
    SDL_VirtualJoystickDesc d{};
    d.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION; d.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER; d.name = name; d.vendor_id = vendor; d.product_id = product;
    d.naxes = SDL_CONTROLLER_AXIS_MAX; d.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
    d.Rumble = [](void *, Uint16 low, Uint16) { if (low) ++rumbles; return 0; };
    index = SDL_JoystickAttachVirtualEx(&d);
    stick = SDL_JoystickOpen(index);
  }
  void button(int b, bool down) { SDL_JoystickSetVirtualButton(stick, b, down); }
  void axis(int a, int v) { SDL_JoystickSetVirtualAxis(stick, a, Sint16(v)); }
  static int rumbles;
};
int Virtual::rumbles = 0;

class Window : public QWindow {
public:
  QStringList keys;
  void keyPressEvent(QKeyEvent *e) override { keys << QString::number(e->key()) + (e->isAutoRepeat() ? "r" : ""); }
};
static void run(int ms) { QElapsedTimer t; t.start(); while (t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 5); }

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  // Only made-up controllers. A real one would change the results, or rumble.
  for (const char *driver : {"SDL_XINPUT_ENABLED", "SDL_DIRECTINPUT_ENABLED", "SDL_JOYSTICK_HIDAPI", "SDL_JOYSTICK_RAWINPUT", "SDL_JOYSTICK_WGI", "SDL_LINUX_JOYSTICK_CLASSIC"}) qputenv(driver, "0");
  QTemporaryDir home;
  for (const char *data : {"LOCALAPPDATA", "XDG_DATA_HOME"}) qputenv(data, home.path().toLocal8Bit());
  qputenv("QT_QPA_PLATFORM", "offscreen");
  // A folder of our own with only SDL2.dll, so that nothing of Tsuki's is read or changed
  QTemporaryDir tsuki;
  QFile::copy(QString(argv[2]) + "/SDL2.dll", tsuki.path() + "/SDL2.dll");
  qputenv("GAMEPAD_UI_TEST_TSUKI", tsuki.path().toLocal8Bit());
  QGuiApplication app(argc, argv);
  QQmlEngine engine;
  engine.addImportPath(argv[1]);
  QQmlComponent component(&engine);
  component.setData("import XanderFrangos.Gamepad\nHelper { property var seen: []\n onPressed: (f, b, r) => seen.push(f + ' ' + b + (r ? ' again' : '')); property var hands: []; onUsed: id => hands.push(id) }", QUrl());
  std::unique_ptr<QObject> helper(component.create());
  if (!helper) { std::printf("%s\n", qPrintable(component.errorString())); check(false, "the helper loads"); return finish("helper"); }
  const auto seen = [&](bool clear = true) { QStringList all = helper->property("seen").value<QJSValue>().toVariant().toStringList(); if (clear) helper->setProperty("seen", QVariant::fromValue(engine.newArray())); return all.join(", "); };
  const auto pads = [&] { return helper->property("controllers").toList(); };
  const auto of = [&](int i, const char *key) { return pads().value(i).toMap().value(key); };
  const auto names = [&] { QStringList all; for (const auto &p : pads()) all << p.toMap()["name"].toString() + (p.toMap()["enabled"].toBool() ? "" : " off") + " " + p.toMap()["player"].toString(); return all.join(", "); };
  const auto call = [&](const char *what, auto... args) { return QMetaObject::invokeMethod(helper.get(), what, args...); };

  helper->setProperty("active", true);
  check(helper->property("readsControllers").toBool(), "finds Tsuki's SDL2");
  run(60);
  check(pads().isEmpty(), "no real controller takes part");
  {
    Virtual xbox("(Xbox pad)", 0x045e, 0x028e), sony("DualSense", 0x054c, 0x0ce6), pro("Pro Controller", 0x057e, 0x2009);
    run(80);
    check(names() == "DualSense 1, Pro Controller 2, Xbox pad 3", "lists them in the order they play");
    seen();
    xbox.button(SDL_CONTROLLER_BUTTON_A, true); run(40); xbox.button(SDL_CONTROLLER_BUTTON_A, false); run(40);
    sony.button(SDL_CONTROLLER_BUTTON_B, true); run(40); sony.button(SDL_CONTROLLER_BUTTON_B, false); run(40);
    check(seen() == "xbox south, playstation east", "buttons, with the kind of controller");
    QStringList hands = helper->property("hands").value<QJSValue>().toVariant().toStringList();
    check(hands.size() == 2 && hands[0] == of(2, "id").toString() && hands[1] == of(0, "id").toString(), "and which one it was");
    // Holding a direction
    xbox.button(SDL_CONTROLLER_BUTTON_DPAD_DOWN, true); run(300);
    check(seen() == "xbox down", "one step at first");
    run(500);
    const auto steps = seen().split(", ");
    xbox.button(SDL_CONTROLLER_BUTTON_DPAD_DOWN, false); run(40);
    check(steps.size() >= 4 && steps.size() <= 9 && steps.last() == " down again", "then it repeats, faster and faster");
    seen(); run(200); check(seen().isEmpty(), "until it is let go");
    sony.axis(SDL_CONTROLLER_AXIS_LEFTX, 25000); run(50); sony.axis(SDL_CONTROLLER_AXIS_LEFTX, 15000); run(50); sony.axis(SDL_CONTROLLER_AXIS_LEFTX, 25000); run(50);
    check(seen() == "playstation right", "the stick counts once until it is back");
    sony.axis(SDL_CONTROLLER_AXIS_LEFTX, 0); run(40);
    // The list
    call("move", Q_ARG(QString, of(2, "id").toString()), Q_ARG(int, -1));
    check(names() == "DualSense 1, Xbox pad 2, Pro Controller 3", "moves up");
    call("setEnabled", Q_ARG(QString, of(0, "id").toString()), Q_ARG(bool, false));
    check(names() == "DualSense off 0, Xbox pad 1, Pro Controller 2", "off, and the others move up");
    check(!of(0, "canMoveUp").toBool() && of(0, "canMoveDown").toBool() && !of(2, "canMoveDown").toBool(), "the ends can't move further");
    QFile saved(home.path() + "/tsuki/xanderfrangos/controllers.json");
    check(saved.open(QIODevice::ReadOnly) && saved.readAll().contains("054c:0ce6"), "keeps it for the stream");
    call("identify", Q_ARG(QString, of(1, "id").toString())); run(450);
    check(Virtual::rumbles == 2, "identify rumbles twice");
    // The Controllers plugin has to know them by the same names
    SdlPads plugin; std::vector<Pad> theirs;
    check(plugin.open(), "the plugin's half opens"); plugin.read(theirs);
    std::set<std::string> a, b;
    for (const Pad &p : theirs) a.insert(p.key);
    for (const auto &p : pads()) b.insert(p.toMap()["id"].toString().toStdString());
    check(a == b && a.size() == 3, "the plugin knows them by the same names");
    // A stream takes over, and gives them back
    helper->setProperty("released", true); seen();
    xbox.button(SDL_CONTROLLER_BUTTON_A, true); run(60);
    check(seen().isEmpty() && !helper->property("readsControllers").toBool(), "lets go of them for a stream");
  }
  // Keys go to the window, and the repeat flag with them
  Window window;
  call("send", Q_ARG(QWindow *, &window), Q_ARG(int, int(Qt::Key_Down)), Q_ARG(bool, true));
  call("send", Q_ARG(QWindow *, &window), Q_ARG(int, int(Qt::Key_Return)), Q_ARG(bool, false));
  check(window.keys == QStringList({QString::number(Qt::Key_Down) + "r", QString::number(Qt::Key_Return)}), "sends keys");
  // Files
  bool ok = false; QVariantMap back;
  call("save", Q_RETURN_ARG(bool, ok), Q_ARG(QString, "games"), Q_ARG(QVariantMap, (QVariantMap{{"a", QVariantMap{{"fps", 120}}}})));
  call("load", Q_RETURN_ARG(QVariantMap, back), Q_ARG(QString, "games"));
  check(ok && back["a"].toMap()["fps"].toInt() == 120, "keeps files");
  call("save", Q_RETURN_ARG(bool, ok), Q_ARG(QString, "../games"), Q_ARG(QVariantMap, QVariantMap()));
  check(!ok, "only in one folder");
  call("announce", Q_ARG(QVariantMap, (QVariantMap{{"app", "7"}, {"name", "Tüte \"x\""}})));
  const QByteArray note = qgetenv("TSUKI_GAMEPAD_UI_STREAM");
  check(note.contains("\"app\":\"7\"") && note.contains("answer.json"), "tells the menu about the stream");
  const auto reply = [&](const QByteArray &launch) { QFile f(home.path() + "/tsuki/xanderfrangos/answer.json"); check(f.open(QIODevice::WriteOnly) && f.write("{\"bitrate\":60000,\"launch\":\"" + launch + "\"}") > 0, "the menu answers"); };
  const auto launched = [] { return QJsonDocument::fromJson(qgetenv("TSUKI_GAMEPAD_UI_STREAM")).object()["launch"].toString().toUtf8(); };
  const QByteArray first = launched();
  reply(first);
  call("answer", Q_RETURN_ARG(QVariantMap, back)); check(!first.isEmpty() && back["bitrate"].toInt() == 60000 && back.size() == 1, "and it is read");
  call("announce", Q_ARG(QVariantMap, (QVariantMap{{"app", "7"}})));
  check(launched() != first, "every start is another one");
  reply(first); call("answer", Q_RETURN_ARG(QVariantMap, back)); check(back.isEmpty() && !QFile::exists(home.path() + "/tsuki/xanderfrangos/answer.json"), "an answer about an earlier one is dropped");
  reply(first);
  call("answer", Q_RETURN_ARG(QVariantMap, back)); check(back.isEmpty() && qgetenv("TSUKI_GAMEPAD_UI_STREAM").isEmpty(), "once");
  // The blur
  auto *blurred = static_cast<QQuickImageProvider *>(engine.imageProvider("blurred"));
  auto *ramp = static_cast<QQuickImageProvider *>(engine.imageProvider("tvgradient"));
  check(blurred && ramp, "has both image makers");
  QImage art(365, 507, QImage::Format_RGB32);
  for (int y = 0; y < art.height(); ++y) for (int x = 0; x < art.width(); ++x) art.setPixel(x, y, qRgb(x / 2, y / 3, (x / 40 + y / 40) % 2 ? 200 : 40));
  const QString path = home.path() + "/art.png"; art.save(path);
  const QString id = QString::fromLatin1(QUrl::fromLocalFile(path).toString().toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)) + ".73.FF11141C.FF0A0C10.590B0D12.E60B0D12";
  QElapsedTimer t; t.start();
  const QImage big = blurred ? blurred->requestImage(id, nullptr, QSize(2560, 1440)) : QImage();
  std::printf("blurring for 1440p took %lld ms\n", qlonglong(t.elapsed()));
  check(big.size() == QSize(2560, 1440), "fills the window");
  if (argc > 3) big.save(QString(argv[3]) + "/backdrop.png");
  // No bands: a flat run of equal pixels, in the slow part of the gradient, would show as one
  int longest = 0;
  for (int y = 0; y < big.height(); y += 90) for (int x = 1, n = 1; x < big.width(); ++x) { n = big.pixel(x, y) == big.pixel(x - 1, y) ? n + 1 : 1; longest = std::max(longest, n); }
  std::printf("longest run of one color: %d pixels\n", longest);
  check(longest < 60, "without bands");
  return finish("helper");
}
