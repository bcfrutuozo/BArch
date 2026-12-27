// barch-files-bus: what the other programs ask a file manager for, over D-Bus (Linux). It has no window: it starts barch-files.
//   org.freedesktop.FileManager1                      "show in folder" of browsers and the like
//   org.freedesktop.impl.portal.desktop.barch         the "open" and "save" dialogs, for xdg-desktop-portal
// D-Bus starts it at the first request (`barch files integrate` puts its files in place) and it stays: an exit could lose a call.
#include "bus.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMetaType>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUrl>

static QString program() { return qEnvironmentVariable("BARCH_FILES", QCoreApplication::applicationDirPath() + "/barch-files"); }

// the folder each program was last in, for those that do not say one
static QString lastPath() { return qEnvironmentVariable("XDG_STATE_HOME", QDir::homePath() + "/.local/state") + "/barch/files-picked.json"; }
static QJsonObject last() {
    QFile f(lastPath());
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}
static void remember(const QString &app, const QString &folder) {
    QJsonObject o = last();
    if (o[app].toString() == folder) return;
    o[app] = folder;
    QDir().mkpath(QFileInfo(lastPath()).path());
    QSaveFile f(lastPath());
    if (f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson()) > 0) f.commit();
}

// ---- a dialog
Dialog::Dialog(const QString &handle, const QDBusMessage &call, const QJsonObject &ask, const QList<Filter> &filters, const QString &program) : m_handle(handle), m_call(call), m_ask(ask), m_filters(filters) {
    QDBusConnection::sessionBus().registerObject(handle, this, QDBusConnection::ExportScriptableSlots);
    m_window.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(&m_window, &QProcess::readyReadStandardOutput, this, [this] {
        m_said += m_window.readAllStandardOutput();
        const qsizetype at = m_said.indexOf('\n');
        if (at < 0 || m_done) return;
        const QJsonObject o = QJsonDocument::fromJson(m_said.first(at)).object();
        QStringList uris;
        for (const QJsonValue &p : o["paths"].toArray()) uris << QUrl::fromLocalFile(p.toString()).toString(QUrl::FullyEncoded);
        if (uris.isEmpty()) return;
        const QString first = o["paths"].toArray().first().toString();
        remember(m_ask["app"].toString(), m_ask["directory"].toBool() ? first : QFileInfo(first).path());
        QVariantMap results{{"uris", uris}, {"writable", true}};
        if (const int i = o["filter"].toInt(-1); i >= 0 && i < m_filters.size()) results["current_filter"] = QVariant::fromValue(m_filters[i]);
        QList<Option> choices;
        const QJsonObject said = o["choices"].toObject();
        for (const QString &id : said.keys()) choices.append({id, said[id].toString()});
        if (!choices.isEmpty()) results["choices"] = QVariant::fromValue(choices);
        reply(0, results);          // the window may stay a while, to end a copy
    });
    connect(&m_window, &QProcess::finished, this, [this](int code, QProcess::ExitStatus how) { reply(how == QProcess::NormalExit && code == 0 ? 1 : 2, {}); deleteLater(); });
    connect(&m_window, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { qWarning("%s", qPrintable(m_window.errorString())); reply(2, {}); deleteLater(); } });
    m_window.start(program, {"--pick"});
    m_window.write(QJsonDocument(ask).toJson(QJsonDocument::Compact));
    m_window.closeWriteChannel();
}
Dialog::~Dialog() { m_window.disconnect(this); if (m_window.state() != QProcess::NotRunning) { m_window.terminate(); m_window.waitForFinished(500); } }
void Dialog::reply(uint response, const QVariantMap &results) {
    if (m_done) return;
    m_done = true;
    QDBusConnection::sessionBus().unregisterObject(m_handle);
    QDBusConnection::sessionBus().send(m_call.createReply({response, results}));
}
void Dialog::Close() {
    reply(2, {});
    m_window.terminate();
}

// ---- the requests
static QString path(const QVariant &bytes) { return QFile::decodeName(bytes.toByteArray().constData()); }          // up to its final zero
template <typename T> static T of(const QVariant &v) { return v.canConvert<QDBusArgument>() ? qdbus_cast<T>(v.value<QDBusArgument>()) : v.value<T>(); }

uint Chooser::start(const QString &kind, const QDBusObjectPath &handle, const QString &app, const QString &title, const QVariantMap &options) {
    setDelayedReply(true);
    QList<Filter> filters = of<QList<Filter>>(options["filters"]);
    int at = 0;
    if (options.contains("current_filter")) {
        const Filter now = of<Filter>(options["current_filter"]);
        at = -1;
        for (int i = 0; i < filters.size() && at < 0; ++i) if (filters[i].name == now.name) at = i;
        if (at < 0) { filters.prepend(now); at = 0; }
    }
    QJsonArray lines, choices, names;
    for (const Filter &f : std::as_const(filters)) {
        QJsonArray only;
        for (const Rule &r : f.rules) only.append(r.text);
        lines.append(QJsonObject{{"name", f.name}, {"only", only}});
    }
    for (const Choice &c : of<QList<Choice>>(options["choices"])) {
        QJsonArray list;
        for (const Option &o : c.options) list.append(QJsonArray{o.id, o.label});
        choices.append(QJsonObject{{"id", c.id}, {"label", c.label}, {"options", list}, {"value", c.value}});
    }
    for (const QByteArray &n : of<QList<QByteArray>>(options["files"])) names.append(path(n));
    QString folder = path(options["current_folder"]), name = options["current_name"].toString();
    if (const QString file = path(options["current_file"]); !file.isEmpty()) { folder = QFileInfo(file).path(); if (name.isEmpty()) name = QFileInfo(file).fileName(); }
    if (folder.isEmpty()) folder = last()[app].toString();
    if (folder.isEmpty() || !QFileInfo(folder).isDir()) folder = QDir::homePath();
    const QJsonObject ask{{"kind", kind}, {"title", title}, {"accept", options["accept_label"].toString().remove('_')}, {"app", app}, {"multiple", options["multiple"].toBool()},
        {"directory", options["directory"].toBool()}, {"folder", folder}, {"name", name}, {"names", names}, {"filters", lines}, {"filter", at}, {"choices", choices}};
    (new Dialog(handle.path(), message(), ask, filters, program()))->setParent(this);
    return 0;
}
uint Chooser::OpenFile(const QDBusObjectPath &handle, const QString &app, const QString &, const QString &title, const QVariantMap &options, QVariantMap &) { return start("open", handle, app, title, options); }
uint Chooser::SaveFile(const QDBusObjectPath &handle, const QString &app, const QString &, const QString &title, const QVariantMap &options, QVariantMap &) { return start("save", handle, app, title, options); }
uint Chooser::SaveFiles(const QDBusObjectPath &handle, const QString &app, const QString &, const QString &title, const QVariantMap &options, QVariantMap &) { return start("files", handle, app, title, options); }

// ---- show in folder
void Manager::open(const QStringList &uris) {
    // one window, in a unit of its own: it must not end with this one. The first is enough: programs send the files of one folder
    for (const QString &u : uris) {
        const QUrl url(u);
        const QString p = url.isLocalFile() ? url.toLocalFile() : u.startsWith('/') ? u : QString();
        if (p.isEmpty()) continue;
        if (qEnvironmentVariableIsSet("BARCH_FILES")) QProcess::startDetached(program(), {p});          // a test
        else QProcess::startDetached("uwsm", {"app", "--", program(), p});
        return;
    }
}
void Manager::ShowFolders(const QStringList &uris, const QString &) { open(uris); }
void Manager::ShowItems(const QStringList &uris, const QString &) { open(uris); }
void Manager::ShowItemProperties(const QStringList &uris, const QString &) { open(uris); }

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    qDBusRegisterMetaType<Rule>();
    qDBusRegisterMetaType<QList<Rule>>();
    qDBusRegisterMetaType<Filter>();
    qDBusRegisterMetaType<QList<Filter>>();
    qDBusRegisterMetaType<Option>();
    qDBusRegisterMetaType<QList<Option>>();
    qDBusRegisterMetaType<Choice>();
    qDBusRegisterMetaType<QList<Choice>>();
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect({}, "/org/freedesktop/DBus/Local", "org.freedesktop.DBus.Local", "Disconnected", &app, SLOT(quit()));          // the session is over
    Chooser chooser;
    Manager manager;
    bus.registerObject("/org/freedesktop/portal/desktop", &chooser, QDBusConnection::ExportScriptableSlots);
    bus.registerObject("/org/freedesktop/FileManager1", &manager, QDBusConnection::ExportScriptableSlots);
    const bool dialogs = bus.registerService("org.freedesktop.impl.portal.desktop.barch");
    // the other may still be Thunar's, while it is there
    const bool folders = bus.registerService("org.freedesktop.FileManager1");
    if (!dialogs && !folders) { qWarning("no name on the bus: %s", qPrintable(bus.lastError().message())); return 1; }
    return QCoreApplication::exec();
}
