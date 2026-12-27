#include "shots.h"
#include "background.h"
#include "picture.h"
#include "shapes.h"
#include "sys.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QThread>

#include <utility>

namespace shot {

QString folder() { return QDir::homePath() + "/Pictures/Screenshots"; }

static int ran(const QStringList &c, const QByteArray &in, QByteArray *out, QByteArray *err = nullptr) {
    QProcess p;
    p.start(c.first(), c.mid(1));
    if (!p.waitForStarted()) { if (err) *err = (c.first() + " is not installed").toUtf8(); return -1; }
    p.write(in);
    p.closeWriteChannel();
    p.waitForFinished(-1);
    if (out) *out = p.readAllStandardOutput();
    if (err) *err = p.readAllStandardError();
    return p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
}

QString take(const QString &mode, int delay, QString *error) {
    if (delay > 0) QThread::sleep(delay);
    QByteArray monitors, clients, out, err;
    ran({"hyprctl", "-j", "monitors"}, {}, &monitors);
    QStringList what;
    if (mode == "screen") {
        for (const QJsonValue &v : QJsonDocument::fromJson(monitors).array()) if (v["focused"].toBool()) what = {"-o", v["name"].toString()};
    } else if (mode == "window") {
        QByteArray one;
        ran({"hyprctl", "-j", "activewindow"}, {}, &one);
        const QJsonObject w = QJsonDocument::fromJson(one).object();
        const QJsonArray at = w["at"].toArray(), size = w["size"].toArray();
        if (at.size() != 2) { *error = "No window has the focus"; return {}; }
        what = {"-g", QString("%1,%2 %3x%4").arg(at[0].toInt()).arg(at[1].toInt()).arg(size[0].toInt()).arg(size[1].toInt())};
    } else {
        ran({"hyprctl", "-j", "clients"}, {}, &clients);
        const int code = ran({"slurp", "-d"}, boxes(clients, monitors).toUtf8(), &out, &err);
        if (code != 0) { if (code < 0) *error = QString::fromUtf8(err); return {}; }          // Esc
        what = {"-g", QString::fromUtf8(out).trimmed()};
        QThread::msleep(80);          // slurp's own shade goes first
    }
    QDir().mkpath(folder());
    const QString to = kit::freeName(folder() + '/' + QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss") + ".png");
    if (ran(QStringList{"grim"} + what + QStringList{to}, {}, nullptr, &err) != 0) { *error = QString::fromUtf8(err).trimmed(); return {}; }
    return to;
}

Shots::Shots(QObject *parent) : QObject(parent) {}
Shots::~Shots() { *m_gone = true; }

void Shots::look() {
    files::pool()->start([this, gone = m_gone] {
        QStringList l;
        for (const QFileInfo &f : QDir(folder()).entryInfoList(QDir::Files, QDir::Time)) if (picture::shown(f.fileName())) l << f.filePath();
        QMetaObject::invokeMethod(qApp, [this, gone, l] { if (*gone || l == m_list) return; m_list = l; emit listChanged(); }, Qt::QueuedConnection);
    });
}
void Shots::take(const QString &mode, int delay, const QJSValue &done) {
    auto held = std::make_shared<QJSValue>(done);          // called and let go only here
    auto *t = QThread::create([this, gone = m_gone, mode, delay, held] {
        QString error;
        const QString path = shot::take(mode, delay, &error);
        QMetaObject::invokeMethod(qApp, [this, gone, held, path, error] { const QJSValue f = std::exchange(*held, {}); if (*gone) return; f.call({path, error}); look(); }, Qt::QueuedConnection);
    });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}
void Shots::paste(const QJSValue &done) {
    const QImage i = QGuiApplication::clipboard()->image();
    if (i.isNull()) { done.call({QString(), QString("No picture was copied")}); return; }
    auto held = std::make_shared<QJSValue>(done);
    files::pool()->start([this, gone = m_gone, i, held] {
        QDir().mkpath(folder());
        const QString to = kit::freeName(folder() + '/' + QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss") + ".png");
        QString error;
        const bool ok = picture::save(i, to, &error);
        QMetaObject::invokeMethod(qApp, [this, gone, held, ok, to, error] { const QJSValue f = std::exchange(*held, {}); if (*gone) return; f.call({ok ? to : QString(), error}); look(); }, Qt::QueuedConnection);
    });
}
void Shots::pin(const QString &path) { kit::launch({QCoreApplication::applicationDirPath() + "/barch-pin", path}); }
void Shots::throwAway(const QString &path) { const QString why = kit::toTrash({path}); emit told(why.isEmpty() ? "Moved to the trash" : why, !why.isEmpty()); look(); }
QString Shots::when(const QString &path) const {
    const QDateTime t = QFileInfo(path).lastModified();
    const qint64 days = t.date().daysTo(QDate::currentDate());
    return (days == 0 ? "Today" : days == 1 ? "Yesterday" : QLocale(QLocale::English).toString(t.date(), "d MMM yyyy")) + t.toString(" HH:mm");
}

}  // namespace shot
