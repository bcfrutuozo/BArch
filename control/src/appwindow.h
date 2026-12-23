// What the programs with a window share (barch-control, barch-armory): Vulkan, the fonts, where the repo is, one window per
// program and the picture of --grab.
#pragma once
#include <QString>

class QQuickWindow;

namespace appwindow {

void prepare();          // after the QGuiApplication, before any window
QString findRepo();      // <repo>/control/build/<preset>[/dist] is where the programs run from; also put in BARCH_REPO
// a window of `app` already open takes `where` (its summon(where)) and this start ends
bool handOver(const QString &app, const QString &where);
// answers handOver(); with `grab`, draws, saves the picture there and quits instead
void show(QQuickWindow *win, const QString &app, const QString &grab);

}  // namespace appwindow
