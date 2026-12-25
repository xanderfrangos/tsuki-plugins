#include <QQmlEngine>
#include <QQmlExtensionPlugin>
#include "fork/blurredimageprovider.h"
#include "fork/gradientimageprovider.h"
#include "helper.h"

class GamepadPlugin : public QQmlExtensionPlugin {
  Q_OBJECT
  Q_PLUGIN_METADATA(IID QQmlExtensionInterface_iid)
public:
  void registerTypes(const char *uri) override { qmlRegisterType<Helper>(uri, 1, 0, "Helper"); }
  void initializeEngine(QQmlEngine *engine, const char *) override {
    engine->addImageProvider("blurred", new BlurredImageProvider);
    engine->addImageProvider("tvgradient", new GradientImageProvider);
  }
};
#include "plugin.moc"
