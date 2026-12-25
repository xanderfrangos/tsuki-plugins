#pragma once
// What a launcher made of QML can't do itself: read every kind of controller,
// keep files, and blur box art without bands. Main.qml works without it, with
// less to offer.
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariant>
#include <QWindow>
#include <memory>

class Helper : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)      // the launcher has the screen
  Q_PROPERTY(bool released READ released WRITE setReleased NOTIFY releasedChanged) // a stream has the controllers
  Q_PROPERTY(QVariantMap rules READ rules WRITE setRules NOTIFY rulesChanged)   // settings of the Controllers plugin
  Q_PROPERTY(QVariantList controllers READ controllers NOTIFY controllersChanged)
  Q_PROPERTY(bool readsControllers READ readsControllers NOTIFY activeChanged)
public:
  explicit Helper(QObject *parent = nullptr);
  ~Helper() override;
  bool active() const { return active_; }
  bool released() const { return released_; }
  bool readsControllers() const { return pads != nullptr; }
  QVariantMap rules() const { return rules_; }
  QVariantList controllers() const { return controllers_; }
  void setActive(bool on);
  void setReleased(bool on);
  void setRules(const QVariantMap &rules);

  // Sends a key to the window the way Tsuki's launcher does for its own controller buttons
  Q_INVOKABLE void send(QWindow *window, int key, bool repeat);
  Q_INVOKABLE void setEnabled(const QString &id, bool on);
  Q_INVOKABLE void move(const QString &id, int by);
  Q_INVOKABLE void identify(const QString &id);
  // Small JSON files next to Tsuki's plugin settings
  Q_INVOKABLE QVariantMap load(const QString &name) const;
  Q_INVOKABLE bool save(const QString &name, const QVariantMap &what) const;
  // Tells the in-stream menu about the stream that starts next, and reads what it
  // wants changed once the stream has ended
  Q_INVOKABLE void announce(const QVariantMap &stream);
  Q_INVOKABLE QVariantMap answer();
Q_SIGNALS:
  void activeChanged();
  void releasedChanged();
  void rulesChanged();
  void controllersChanged();
  void pressed(const QString &family, const QString &button, bool repeat);
  void used(const QString &id); // a button on this controller

private:
  struct Pads;
  std::unique_ptr<Pads> pads;
  QTimer timer;
  bool active_ = false, released_ = false;
  QVariantMap rules_;
  QVariantList controllers_;
  void follow();
  void poll();
  void list();
  void rumble(const QString &id);
  QString file(const QString &name) const;
};
