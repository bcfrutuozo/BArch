#include "bindsmodel.h"

#include "bindsettings.h"

#include <QCoreApplication>
#include <QDebug>
#include <QHash>
#include <QSet>

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined(Q_OS_LINUX)
#include "programs_linux.h"
#endif

namespace {

// what the layout in use writes on it
QString labelOf(const keynames::Key &k) {
    if (*k.label) return QString::fromUtf8(k.label);
#ifdef Q_OS_WIN
    const UINT c = MapVirtualKeyW(MapVirtualKeyW(k.scan, MAPVK_VSC_TO_VK_EX), MAPVK_VK_TO_CHAR) & 0x7FFFFFFF;          // the high bit: a dead key
    if (c > 32) return QString(QChar(static_cast<char16_t>(c))).toUpper();
#else
    static const QHash<QByteArrayView, QString> us{{"minus", "-"}, {"equal", "="}, {"grave", "`"}, {"lbrace", "["}, {"rbrace", "]"}, {"colon", ";"},
                                                   {"quote", "'"}, {"bslash", "\\"}, {"bslash_iso", "\\ (ISO)"}, {"comma", ","}, {"dot", "."}, {"slash", "/"}};
    if (const auto it = us.find(k.name); it != us.end()) return *it;
#endif
    return QString::fromUtf8(k.name).toUpper();
}

QString labelOf(int key) { return labelOf(keynames::all()[static_cast<size_t>(key)]); }

int appAt(const QJsonArray &apps, const QString &exe) {
    for (qsizetype i = 0; i < apps.size(); i++)
        if (apps[i].toObject()["exe"].toString().compare(exe, Qt::CaseInsensitive) == 0) return static_cast<int>(i);
    return -1;
}

}  // namespace

KeyBinds::KeyBinds(QObject *parent) : QObject(parent) {
    const auto look = [this] {
        watch();
        load();
    };
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, look);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, look);
    QDir().mkpath(QFileInfo(bindsettings::path()).absolutePath());
    look();
}

KeyBinds::~KeyBinds() { stopListening(); }

// the file is replaced when written, which ends its watch: the folder's says so
void KeyBinds::watch() {
    const QFileInfo f(bindsettings::path());
    if (!m_watcher.directories().contains(f.absolutePath())) m_watcher.addPath(f.absolutePath());
    if (f.exists() && !m_watcher.files().contains(f.absoluteFilePath())) m_watcher.addPath(f.absoluteFilePath());
}

void KeyBinds::load() {
    const QJsonObject o = lightsettings::readJson(bindsettings::path());
    if (m_revision && o == m_file) return;
    m_file = o;
    m_revision++;
    emit changed();
}

bool KeyBinds::save(const QJsonObject &o) {
    // one that is there but cannot be read is somebody's, not an empty one to write over
    if (QFile f(bindsettings::path()); f.exists() && (!f.open(QIODevice::ReadOnly) || !QJsonDocument::fromJson(f.readAll()).isObject())) {
        qWarning() << "keys: not valid JSON, left alone:" << bindsettings::path();
        return false;
    }
    if (!bindsettings::write(o)) {
        qWarning() << "keys: could not write" << bindsettings::path();
        return false;
    }
    watch();
    load();
    return true;
}

// ---------------------------------------------------------------- the binds

QVariantList KeyBinds::keys() const {
    QVariantList out;
    for (const auto &k : keynames::all()) out.append(QVariantMap{{"label", labelOf(k)}, {"value", QString::fromUtf8(k.name)}});
    return out;
}

QStringList KeyBinds::apps() const {
    QStringList out;
    const QJsonArray apps = m_file["apps"].toArray();
    for (const auto &a : apps) out.append(a.toObject()["exe"].toString());
    return out;
}

QString KeyBinds::name(const QString &button) const {
    const int b = corsair::button(button.toStdString());
    return b < 0 ? button : QString::fromUtf8(corsair::kButtons[static_cast<size_t>(b)].label);
}

QVariantMap KeyBinds::action(const QString &app, const QString &button) const {
    QJsonObject from = m_file;
    if (!app.isEmpty()) {
        const QJsonArray apps = m_file["apps"].toArray();
        const int i = appAt(apps, app);
        if (i < 0) return {};
        from = apps[i].toObject();
    }
    return from["keys"].toObject()[button].toObject().toVariantMap();
}

bool KeyBinds::set(const QString &app, const QString &button, const QVariantMap &action) {
    if (corsair::button(button.toStdString()) < 0 || (!action.isEmpty() && !problem(action).isEmpty())) return false;
    const auto change = [&](QJsonObject o) {
        QJsonObject keys = o["keys"].toObject();
        if (action.isEmpty()) keys.remove(button);
        else keys[button] = QJsonObject::fromVariantMap(action);
        o["keys"] = keys;
        return o;
    };
    QJsonObject o = m_file;
    if (app.isEmpty()) {
        o = change(o);
    } else {
        QJsonArray apps = o["apps"].toArray();
        const int i = appAt(apps, app);
        if (i < 0) return false;
        apps[i] = change(apps[i].toObject());
        o["apps"] = apps;
    }
    return save(o);
}

QString KeyBinds::problem(const QVariantMap &action) const {
    std::string error;
    return bindsettings::action(QJsonObject::fromVariantMap(action), &error) ? QString() : QString::fromStdString(error);
}

QString KeyBinds::describe(const QVariantMap &action) const {
    const QString what = action["do"].toString();
    if (what == "keys") {
        const auto keys = binds::parseKeys(action["keys"].toString().toStdString());
        if (!keys) return "?";
        QStringList parts;
        for (const int k : *keys) parts.append(labelOf(k));
        return parts.join(" + ");
    }
    if (what == "macro") return action["repeat"].toBool() ? "Macro (repeats)" : "Macro";
    if (what == "text") return '"' + action["text"].toString().simplified() + '"';
    if (what == "open") {
        const QString target = action["target"].toString(), file = QFileInfo(target).fileName();
        return "Open " + (target.contains("://") || file.isEmpty() ? target : file);
    }
    return what == "none" ? "Nothing" : "";
}

QString KeyBinds::keyOfScan(uint scan) const {
#ifdef Q_OS_WIN
    const int k = keynames::fromScan(static_cast<uint16_t>((scan & 0x100 ? 0xE000 : 0) | (scan & 0xFF)));
#else
    const int k = keynames::fromEvdev(static_cast<int>(scan) - 8);          // xkb's, eight over the kernel's
#endif
    return k < 0 ? QString() : QString::fromUtf8(keynames::all()[static_cast<size_t>(k)].name);
}

bool KeyBinds::isModifier(const QString &key) const { return keynames::modifier(keynames::find(key.toStdString())); }

// ---------------------------------------------------------------- the programs

QString KeyBinds::addApp(const QString &exe) {
    const QString name = QFileInfo(QDir::fromNativeSeparators(exe.trimmed().remove('"'))).fileName().toLower();
    if (name.isEmpty()) return {};
    QJsonObject o = m_file;
    QJsonArray apps = o["apps"].toArray();
    if (appAt(apps, name) < 0) {
        apps.append(QJsonObject{{"exe", name}, {"keys", QJsonObject()}});
        o["apps"] = apps;
        if (!save(o)) return {};
    }
    return name;
}

void KeyBinds::removeApp(const QString &exe) {
    QJsonObject o = m_file;
    QJsonArray apps = o["apps"].toArray();
    const int i = appAt(apps, exe);
    if (i < 0) return;
    apps.removeAt(i);
    o["apps"] = apps;
    save(o);
}

// those with a window
QStringList KeyBinds::openPrograms() const {
    QSet<QString> found;
#ifdef Q_OS_WIN
    EnumWindows([](HWND w, LPARAM p) -> BOOL {
        DWORD pid = 0;
        if (!IsWindowVisible(w) || GetWindowTextLengthW(w) == 0 || !GetWindowThreadProcessId(w, &pid) || pid == GetCurrentProcessId()) return TRUE;
        const HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!h) return TRUE;
        wchar_t path[1024];
        DWORD n = 1024;
        if (QueryFullProcessImageNameW(h, 0, path, &n))
            reinterpret_cast<QSet<QString> *>(p)->insert(QFileInfo(QString::fromWCharArray(path, static_cast<qsizetype>(n))).fileName().toLower());
        CloseHandle(h);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&found));
#elif defined(Q_OS_LINUX)
    const QJsonArray windows = programs::hyprland("clients").array();
    for (const auto &w : windows)
        if (const qint64 pid = w.toObject()["pid"].toInteger(); pid != QCoreApplication::applicationPid())
            if (const QString name = programs::ofPid(pid); !name.isEmpty()) found.insert(name);
#endif
    QStringList out(found.begin(), found.end());
    out.sort();
    return out;
}

// ---------------------------------------------------------------- which one is pressed

void KeyBinds::setListening(bool v) {
    if (v == m_listening) return;
    m_listening = v;
    if (v) listen();
    else stopListening();
    emit listeningChanged();
}

void KeyBinds::listen() {
    std::unique_ptr<hid::Listener> l;
    try {
        l = corsair::listen();
    } catch (const std::exception &e) {
        qWarning() << "keys:" << e.what();
    }
    if (!l) return;
    m_threads.emplace_back([this, from = l.get()] {
        uint32_t was = 0;
        try {
            while (const auto r = from->next()) {
                const auto now = corsair::buttons(*r);
                if (!now) continue;
                for (const auto &b : corsair::kButtons) {
                    const bool down = *now >> b.bit & 1;
                    if (down != static_cast<bool>(was >> b.bit & 1))
                        QMetaObject::invokeMethod(this, [this, name = QString::fromUtf8(b.name), down] { emit pressed(name, down); }, Qt::QueuedConnection);
                }
                was = *now;
            }
        } catch (const std::exception &) {          // unplugged: the page listens again when it is opened
        }
    });
    m_listeners.push_back(std::move(l));
}

void KeyBinds::stopListening() {
    for (auto &l : m_listeners) l->stop();
    for (auto &t : m_threads) t.join();
    m_threads.clear();
    m_listeners.clear();
}
