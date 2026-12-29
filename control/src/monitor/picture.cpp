#include "picture.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

namespace monitor {

QString picture(const QString &vendor, const QString &model, const QString &kind) {
    if (model.trimmed().isEmpty()) return {};
    QProcess p;
    p.start("python3", {"-I", qEnvironmentVariable("BARCH_REPO") + "/agent/hardware_pics.py", "resolve", "--vendor", vendor, "--model", model, "--kind", kind});
    if (!p.waitForFinished(25000)) { p.kill(); return {}; }
    const QJsonObject o = QJsonDocument::fromJson(p.readAllStandardOutput()).object();
    return o["ok"].toBool() ? o["path"].toString() : QString();
}

}  // namespace monitor
