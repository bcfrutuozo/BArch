#include "sys.h"
#include "background.h"
#include "trash.h"
#ifdef Q_OS_WIN
#include "../reportd/toast.h"
#endif

#include <QClipboard>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QtQml>

namespace kit {

void run(QObject *owner, const QStringList &command, std::function<void(int, const QByteArray &, const QByteArray &)> done, int seconds, const QByteArray &input) {
    auto *p = new QProcess(owner);
    QObject::connect(p, &QProcess::finished, owner, [p, done](int code, QProcess::ExitStatus how) {
        p->deleteLater();
        done(how == QProcess::NormalExit ? code : -1, p->readAllStandardOutput(), p->readAllStandardError());
    });
    QObject::connect(p, &QProcess::errorOccurred, owner, [p, done](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        p->deleteLater();
        done(-1, {}, (p->program() + " is not installed").toUtf8());
    });
    if (seconds > 0) QTimer::singleShot(seconds * 1000, p, &QProcess::kill);
    p->start(command.first(), command.mid(1));
    if (!input.isEmpty()) p->write(input);
    p->closeWriteChannel();
}

#ifdef Q_OS_WIN
void launch(const QStringList &command, const QString &dir) { QProcess::startDetached(command.first(), command.mid(1), dir); }
#else
void launch(const QStringList &command, const QString &dir) {
    QStringList c = command;
    if (!QStandardPaths::findExecutable("uwsm").isEmpty()) c = QStringList{"uwsm", "app", "--"} + c;
    QProcess p;
    p.setProgram(c.first());
    p.setArguments(c.mid(1));
    if (!dir.isEmpty()) p.setWorkingDirectory(dir);
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    p.startDetached();
}
#endif

QString freeName(const QString &path) {
    const QFileInfo f(path);
    const QString name = f.fileName();
    const qsizetype dot = name.lastIndexOf('.');
    const QString stem = f.path() + '/' + (dot > 0 ? name.left(dot) : name), end = dot > 0 ? name.mid(dot) : QString();
    QString to = path;
    for (int i = 2; QFileInfo::exists(to) || QFileInfo(to).isSymLink(); ++i) to = stem + " (" + QString::number(i) + ')' + end;
    return to;
}

QString toTrash(const QStringList &paths) {
    const files::Throwing t = files::toTrash(paths);
    if (!t.failed.isEmpty()) return t.failed.first().second;
    if (!t.homeless.isEmpty()) return "There is no trash where it is: delete it in BArch Files";
    return {};
}

static QString ask(const QImage &image, const QString &tool, const QStringList &before, const QStringList &after) {
    QTemporaryDir dir;
    const QString temp = dir.filePath("p.png");
    if (image.isNull() || !image.save(temp)) return {};
    QProcess p;
    p.start(tool, before + QStringList{temp} + after);
    if (!p.waitForFinished(60000)) p.kill();
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
}
QString textIn(const QImage &image) {
    QImage i = image;
    if (!i.isNull() && std::max(i.width(), i.height()) < 1600) i = i.scaled(i.size() * 2, Qt::KeepAspectRatio, Qt::SmoothTransformation);          // tesseract wants letters of some size
    return ask(i, "tesseract", {}, {"stdout", "-l", "eng+por"});
}
QString codeIn(const QImage &image) { return ask(image, "zbarimg", {"-q", "--raw"}, {}); }

// ---- Sys
QString Sys::home() const { return QDir::homePath(); }
bool Sys::has(const QString &path) const { return QFileInfo::exists(path); }
void Sys::copyText(const QString &text) { QGuiApplication::clipboard()->setText(text); }
#ifdef Q_OS_WIN
void Sys::open(const QString &path) { QDesktopServices::openUrl(QFileInfo::exists(path) ? QUrl::fromLocalFile(path) : QUrl(path)); }
#else
void Sys::open(const QString &path) { launch({"xdg-open", path}); }
#endif
void Sys::show(const QString &path) { launch({QCoreApplication::applicationDirPath() + "/barch-files", path}); }
void Sys::barch(const QStringList &command) { launch(QStringList{"barch"} + command); }
void Sys::terminal(const QStringList &command) { launch(QStringList{"foot"} + command); }
#ifdef Q_OS_WIN
void Sys::notify(const QString &title, const QString &text, const QString &) { static const bool ready = (toast::setup(), true); if (ready) toast::show(title.toStdString(), text.toStdString()); }
#else
void Sys::notify(const QString &title, const QString &text, const QString &app) { run(this, {"barch", "notify", "--app", app, "--", title, text}, [](int, const QByteArray &, const QByteArray &) {}, 10); }
#endif

void Sys::toPhone(const QStringList &paths, const QJSValue &done) {
    run(this, QStringList{"python3", qEnvironmentVariable("BARCH_REPO") + "/agent/drop.py", "offer", "--"} + paths, [this, done](int, const QByteArray &out, const QByteArray &err) {
        QVariantMap m = QJsonDocument::fromJson(out).object().toVariantMap();
        if (!m.contains("ok")) m = {{"ok", false}, {"error", QString::fromUtf8(err).trimmed().section('\n', -1)}};
        done.call({qjsEngine(this)->toScriptValue(m)});
    }, 30);
}

void Sys::pick(const QVariantMap &ask, const QJSValue &done) {
    QVariantMap all = ask;
    if (!all.contains("kind")) all["kind"] = "open";
    run(this, {QCoreApplication::applicationDirPath() + "/barch-files", "--pick"}, [this, done](int, const QByteArray &out, const QByteArray &) {
        const QVariantList paths = QJsonDocument::fromJson(out.left(out.indexOf('\n'))).object()["paths"].toArray().toVariantList();
        done.call({qjsEngine(this)->toScriptValue(paths)});
    }, 0, QJsonDocument(QJsonObject::fromVariantMap(all)).toJson());
}

QString Sys::size(double bytes) {
    static const char *const unit[] = {"B", "KB", "MB", "GB", "TB"};
    int i = 0;
    while (bytes >= 999.95 && i < 4) { bytes /= 1000; ++i; }
    return QString::number(bytes, 'f', i == 0 || bytes >= 99.95 ? 0 : 1) + ' ' + unit[i];
}

// ---- Keep
static QString s_name = "app";
QVariantMap Sys::stateOf(const QString &program) const {
    QFile f(qEnvironmentVariable("XDG_STATE_HOME", QDir::homePath() + "/.local/state") + "/barch/" + program + ".json");
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object().toVariantMap() : QVariantMap();
}
static QString keepPath() { return qEnvironmentVariable("XDG_STATE_HOME", QDir::homePath() + "/.local/state") + "/barch/" + s_name + ".json"; }
void Keep::name(const QString &program) { s_name = program; }
Keep::Keep(QObject *parent) : QObject(parent) {
    QFile f(keepPath());
    if (f.open(QIODevice::ReadOnly)) m_all = QJsonDocument::fromJson(f.readAll()).object().toVariantMap();
}
QVariant Keep::get(const QString &key, const QVariant &fallback) const { return m_all.value(key, fallback); }
void Keep::set(const QString &key, const QVariant &given) {
    // a list or an object of the page comes wrapped, and would be written as null
    const QVariant value = given.metaType() == QMetaType::fromType<QJSValue>() ? given.value<QJSValue>().toVariant() : given;
    if (m_all.value(key) == value) return;
    m_all[key] = value;
    QDir().mkpath(QFileInfo(keepPath()).path());
    QSaveFile f(keepPath());
    if (f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(QJsonObject::fromVariantMap(m_all)).toJson()) > 0) f.commit();
}

}  // namespace kit
