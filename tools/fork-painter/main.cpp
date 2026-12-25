// Draws the same scenes as our tests with the fork's own, unchanged painter.
// usage: fork-painter FONTS-FOLDER OUT-FOLDER
#include "SDL_compat.h"
#include <QFontDatabase>
#include <QGuiApplication>
#include <QImage>
#include "backend/systemproperties.h"
#include "streaming/video/overlaypainter.h"
#include "../../plugins/graphs/test/scene.h"
#include "menus.h"
using namespace Overlay;
bool SystemProperties::tv = false;
static QString out;
static void save(SDL_Surface *s, const QString &name) {
  if (!s) { qWarning("%s was not drawn", qPrintable(name)); return; }
  QImage(static_cast<const uchar *>(s->pixels), s->w, s->h, s->pitch, QImage::Format_ARGB32).save(out + "/fork-" + name + ".png");
  SDL_FreeSurface(s);
}
static StatsGraphPoint point(int i) {
  StatsGraphPoint p;
  auto spread = [&](int g, float &mean, float &low, float &high) { const SceneValue v = sceneValue(g, i); mean = v.mean; low = v.mean - v.spread; high = v.mean + v.spread; };
  spread(0, p.incomingFrametimeMs, p.incomingFrametimeMinMs, p.incomingFrametimeMaxMs);
  p.networkMbps = sceneValue(1, i).mean; p.videoMbps = sceneSecond(1, i);
  p.networkLatencyMs = sceneValue(2, i).mean; p.networkJitterMs = sceneValue(3, i).mean; p.networkDroppedFrames = sceneValue(4, i).mean;
  spread(5, p.renderingFrametimeMs, p.renderingFrametimeMinMs, p.renderingFrametimeMaxMs);
  spread(6, p.hostProcessingLatencyMs, p.hostProcessingLatencyMinMs, p.hostProcessingLatencyMaxMs);
  spread(7, p.reassemblyMs, p.reassemblyMinMs, p.reassemblyMaxMs);
  p.queueDepth = sceneValue(8, i).mean; p.jitterDroppedFrames = sceneValue(9, i).mean;
  spread(10, p.decodingFrametimeMs, p.decodingFrametimeMinMs, p.decodingFrametimeMaxMs);
  spread(11, p.decodingTimeMs, p.decodingTimeMinMs, p.decodingTimeMaxMs);
  spread(12, p.renderingTimeMs, p.renderingTimeMinMs, p.renderingTimeMaxMs);
  p.incomingSmoothness = sceneValue(13, i).mean; p.vrrSmoothness = sceneValue(14, i).mean;
  spread(15, p.audioBufferedMs, p.audioBufferedMinMs, p.audioBufferedMaxMs); p.audioTargetMs = sceneSecond(15, i);
  p.audioTroubleEvents = sceneValue(16, i).mean; p.audioUnderruns = sceneSecond(16, i);
  spread(17, p.audioDeviceIntervalMs, p.audioDeviceIntervalMinMs, p.audioDeviceIntervalMaxMs); p.audioDeviceRequestMs = sceneSecond(17, i);
  spread(18, p.presentationLatenessMs, p.presentationLatenessMinMs, p.presentationLatenessMaxMs);
  spread(19, p.timestampLatenessMs, p.timestampLatenessMinMs, p.timestampLatenessMaxMs); p.timestampBufferMs = sceneSecond(19, i);
  spread(20, p.presentedJerkMs, p.presentedJerkMinMs, p.presentedJerkMaxMs); p.timestampHostJerkMs = sceneSecond(20, i);
  spread(21, p.timestampScheduleErrorMs, p.timestampScheduleErrorMinMs, p.timestampScheduleErrorMaxMs);
  spread(22, p.timestampCorrectionMs, p.timestampCorrectionMinMs, p.timestampCorrectionMaxMs); p.timestampReanchors = sceneSecond(22, i);
  spread(23, p.timestampVblankWaitMs, p.timestampVblankWaitMinMs, p.timestampVblankWaitMaxMs); p.timestampTrimMs = sceneSecond(23, i);
  spread(24, p.timestampReleaseToPresentMs, p.timestampReleaseToPresentMinMs, p.timestampReleaseToPresentMaxMs); p.timestampRenderLeadMs = sceneSecond(24, i);
  spread(25, p.captureToDisplayLatencyMs, p.captureToDisplayLatencyMinMs, p.captureToDisplayLatencyMaxMs);
  return p;
}
int main(int argc, char **argv) {
  QGuiApplication app(argc, argv);
  if (argc < 3) return 2;
  out = QString::fromLocal8Bit(argv[2]);
  for (const char *f : {"Figtree-Regular", "Figtree-Medium", "Figtree-SemiBold", "Figtree-Bold", "Sora-SemiBold"}) QFontDatabase::addApplicationFont(QString::fromLocal8Bit(argv[1]) + "/" + f + ".ttf");
  const QFont plain = app.font();
  std::vector<StatsGraphPoint> points;
  for (int i = 0; i < 100; ++i) points.push_back(point(i));
  for (bool tv : {false, true}) {
    SystemProperties::tv = tv;
    QFont font = plain; // as in the fork's main.cpp
    if (tv) { font.setFamily("Figtree"); font.setWeight(QFont::Medium); }
    app.setFont(font);
    const QString look = tv ? "tv" : "desktop";
    StatsGraphStreamInfo info;
    info.width = 2560; info.height = 1440; info.frameRate = 120; info.videoFormat = 0x0200; info.hdr = true; info.renderer = "D3D11"; info.upscaler = "FSR"; info.syncMode = StatsGraphSyncMode::Vrr;
    StatsGraphOverlayCost cost; cost.paintCount = cost.uploadCount = 2; cost.paintMs = cost.uploadMs = 3.105f; cost.paintMaxMs = cost.uploadMaxMs = 3.9f;
    StatsGraphConfig config;
    config.visibleGraphs = 0x1bff;
    save(Painter::paintStatsGraphs(points, 100, config, info, true, cost, 1, QSize(2560, 1440)), "graphs-" + look);
    config.visibleGraphs = (1u << 26) - 1;
    save(Painter::paintStatsGraphs(points, 100, config, info, true, cost, 1, QSize(2560, 1440)), "graphs-" + look + "-all");
    save(Painter::paintStatsGraphs(points, 100, config, info, true, cost, 2, QSize(3840, 2160)), "graphs-" + look + "-4k");
    for (const SceneMenu &m : MENUS) for (int height : {1080, 1440, 2160}) {
      Painter::Menu menu;
      menu.title = QString::fromUtf8(m.title); menu.subtitle = QString::fromUtf8(m.subtitle); menu.footnote = QString::fromUtf8(m.footnote);
      for (int i = 0; i < m.count; ++i) menu.items.append({QString::fromUtf8(m.rows[i].label), QString::fromUtf8(m.rows[i].value), m.rows[i].submenu, m.rows[i].checked});
      for (int i = 0; i < m.hintCount; ++i) menu.hints.append({QString::fromUtf8(m.hints[i].glyph), QColor::fromRgba(m.hints[i].color), QString::fromUtf8(m.hints[i].text)});
      menu.selectedIndex = m.selected; menu.firstVisibleIndex = m.first; menu.maxVisibleItems = m.most; menu.alignRows = m.align;
      save(Painter::paintGamepadMenu(menu, height), QString("menu-%1-%2-%3").arg(look, m.file).arg(height));
    }
  }
  return 0;
}
