#include "places.h"
#include "icons.h"
#include "linuxdrive.h"
#include "trash.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJSValue>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStorageInfo>

#include <algorithm>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <QSocketNotifier>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace files {

static QString glyph(uint code) { return QString::fromUcs4(reinterpret_cast<const char32_t *>(&code), 1); }
static QString statePath() { return QDir::homePath() + "/.local/state/barch/files.json"; }
static const uint kDisk = 0xF02CA, kGames = 0xF0297, kUsb = 0xF11F0, kNas = 0xF08F3, kPhone = 0xF011C, kTrash = 0xF01B4, kGit = 0xF02A2, kFolder = 0xF024B, kVault = 0xF099D, kCloud = 0xF015F, kLinux = 0xF033D, kLocked = 0xF033E;

static QVariantMap place(const QString &label, uint icon, const QString &path) {
    return {{"label", label}, {"icon", glyph(icon)}, {"path", path}, {"note", QString()}, {"used", -1.0}, {"device", QString()}, {"removable", false}, {"mounted", true}};
}

static void room(QVariantMap &p, const QString &path) {          // may wait on a share: never in the window's thread
    const QStorageInfo s(path);
    if (!s.isValid() || !s.isReady() || s.bytesTotal() <= 0) return;
    p["note"] = sizeText(s.bytesAvailable()) + " free";
    p["used"] = 1.0 - double(s.bytesAvailable()) / double(s.bytesTotal());
    if (s.isReadOnly()) p["note"] = "read-only";
}

#ifdef Q_OS_WIN
// this PC's Linux, read-only, as the drive L: (linuxdrive.h): it is asked what the letter leads to, never the drive itself, which would wake WSL
static bool linuxOpen() {
    wchar_t to[512]{};
    return QueryDosDeviceW(L"L:", to, 512) && QString::fromWCharArray(to).contains("wsl.localhost", Qt::CaseInsensitive);
}
#endif

Places::Places(QObject *parent) : QObject(parent) {
    QFile f(statePath());
    if (f.open(QIODevice::ReadOnly)) m_settings = QJsonDocument::fromJson(f.readAll()).object().toVariantMap();
    m_pinned = basics();
    m_roots = {{"Home", home()}};
    m_again.setSingleShot(true);
    m_again.setInterval(400);          // a stick brings several changes in a row
    connect(&m_again, &QTimer::timeout, this, &Places::refresh);
    m_every.setInterval(30000);        // the room left
    connect(&m_every, &QTimer::timeout, this, &Places::refresh);
    m_every.start();
#ifdef Q_OS_WIN
    m_every.setInterval(5000);         // and the drives, which nothing tells about here
#else
    // the kernel says when something is mounted or unmounted
    m_mountsFd = ::open("/proc/self/mountinfo", O_RDONLY | O_CLOEXEC);
    if (m_mountsFd >= 0) {
        m_mounts = new QSocketNotifier(m_mountsFd, QSocketNotifier::Exception, this);
        connect(m_mounts, &QSocketNotifier::activated, this, [this] {
            char buf[4096];
            ::lseek(m_mountsFd, 0, SEEK_SET);
            while (::read(m_mountsFd, buf, sizeof buf) > 0) {}
            m_again.start();
        });
    }
    if (QFileInfo::exists("/dev/disk/by-uuid")) m_disks.addPath("/dev/disk/by-uuid");          // plugged in, not mounted yet
    connect(&m_disks, &QFileSystemWatcher::directoryChanged, this, [this] { m_again.start(); });
#endif
    refresh();
}

Places::~Places() {
    if (m_job) m_job->stopped = true;
#ifndef Q_OS_WIN
    delete m_mounts;
    if (m_mountsFd >= 0) ::close(m_mountsFd);
#endif
}

QString Places::home() const { return QDir::homePath(); }

QStringList Places::pins() const {
    if (m_settings.contains("pins")) return m_settings["pins"].toStringList();
    const QString repo = qEnvironmentVariable("BARCH_REPO");
    return repo.isEmpty() ? QStringList() : QStringList{QDir::cleanPath(repo)};
}

QVariantList Places::basics() const {
    QVariantList out{place("Home", 0xF02DC, home())};
    const auto add = [&](const char *label, uint icon, QStandardPaths::StandardLocation where) {
        const QString p = QStandardPaths::writableLocation(where);
        if (!p.isEmpty() && p != home() && QFileInfo::exists(p)) out.append(place(label, icon, p));
    };
    add("Downloads", 0xF01DA, QStandardPaths::DownloadLocation);
    add("Documents", 0xF0219, QStandardPaths::DocumentsLocation);
    add("Pictures", 0xF02E9, QStandardPaths::PicturesLocation);
    add("Videos", 0xF0381, QStandardPaths::MoviesLocation);
    add("Music", 0xF0387, QStandardPaths::MusicLocation);
    const QString cloud = home() + "/Nextcloud";
    if (QFileInfo::exists(cloud)) out.append(place("Nextcloud", kCloud, cloud));
    for (const QString &p : pins()) {
        if (p == cloud) continue;
        const bool project = QFileInfo::exists(p + "/.git");
        QVariantMap m = place(QFileInfo(p).fileName().isEmpty() ? p : QFileInfo(p).fileName(), project ? kGit : kFolder, p);
        m["own"] = true;
        out.append(m);
    }
    return out;
}

struct Found { QVariantList computer, devices, network; QVariantMap trash; QList<Root> roots; };

static Found look(const QString &home) {
    Found f;
    f.roots.append({"Home", home});
    const auto add = [&](QVariantList &list, const QVariantMap &p) {
        list.append(p);
        if (p["mounted"].toBool()) f.roots.append({p["label"].toString(), p["path"].toString()});
    };
#ifdef Q_OS_WIN
    const bool here = QFileInfo::exists(linuxdrive::script()), linux = here && linuxOpen();
    for (const QStorageInfo &s : QStorageInfo::mountedVolumes()) {
        const QString root = QDir::cleanPath(s.rootPath());          // C:/
        if (linux && root == "L:/") continue;          // it has its own entry
        const UINT type = GetDriveTypeW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(root).utf16()));
        const QString letter = root.left(2), name = s.name();
        const bool system = QDir::cleanPath(qEnvironmentVariable("SystemDrive")) == letter;
        const QString label = system ? "System (" + letter + ")" : (name.isEmpty() ? QString("Disk") : name) + " (" + letter + ")";
        QVariantMap p = place(label, type == DRIVE_REMOTE ? kNas : type == DRIVE_REMOVABLE || type == DRIVE_CDROM ? kUsb : name.contains("game", Qt::CaseInsensitive) ? kGames : kDisk, root);
        room(p, root);
        add(type == DRIVE_REMOTE ? f.network : type == DRIVE_REMOVABLE || type == DRIVE_CDROM ? f.devices : f.computer, p);
    }
    if (here) {
        QVariantMap p = place("Linux (L:)", linux ? kLinux : kLocked, "L:/");
        p["mounted"] = linux;
        p["note"] = linux ? "read-only" : "locked";
        p["device"] = linuxdrive::kDevice;
        p["locks"] = p["removable"] = true;
        add(f.computer, p);
    }
#else
    QProcess lsblk;
    lsblk.start("lsblk", {"-Jb", "-o", "PATH,LABEL,FSTYPE,SIZE,RM,HOTPLUG,MOUNTPOINTS,PARTTYPENAME"});
    lsblk.waitForFinished(5000);
    for (const Volume &v : parseVolumes(lsblk.readAllStandardOutput())) {
        const bool games = v.label.contains("game", Qt::CaseInsensitive);
        QVariantMap p = place(v.label, v.removable ? (v.label.contains("vault", Qt::CaseInsensitive) ? kVault : kUsb) : games ? kGames : kDisk, v.path);
        p["device"] = v.device;
        p["removable"] = v.removable && !v.device.startsWith("/dev/mapper/");          // an unlocked one is the system's to close
        p["mounted"] = v.mounted;
        if (v.mounted) room(p, v.path);
        else p["note"] = "open";
        const bool own = !v.removable && !v.path.startsWith("/mnt/") && !v.path.startsWith("/run/media/") && !v.path.startsWith("/media/");
        add(own ? f.computer : f.devices, p);
    }
    std::stable_sort(f.computer.begin(), f.computer.end(), [](const QVariant &a, const QVariant &b) { return a.toMap()["path"] == "/" && b.toMap()["path"] != "/"; });
    QFile info("/proc/self/mountinfo");
    if (info.open(QIODevice::ReadOnly)) {
        const QList<Mount> mounts = parseMounts(QString::fromUtf8(info.readAll()));
        for (const Root &r : networkPlaces(mounts)) {
            QVariantMap p = place(r.label, kNas, r.path);
            for (const Mount &m : mounts) if (isNetwork(m.type) && m.target.startsWith(r.path)) { room(p, m.target); break; }
            add(f.network, p);
        }
    }
    f.trash = place("Trash", kTrash, homeTrash() + "/files");
    qsizetype n = 0;
    QVariantList all;
    for (const QString &t : allTrashes()) {
        const qsizetype in = trashNames(t).size();
        n += in;
        QString disk = "Home";
        if (t != homeTrash()) {
            const QString top = QFileInfo(t).path();
            disk = QFileInfo(top).fileName();
            for (const Root &r : std::as_const(f.roots)) if (r.path == top) disk = r.label;
            if (in) f.roots.append({"Trash of " + disk, t + "/files"});
        }
        all.append(QVariantMap{{"path", t + "/files"}, {"label", disk}, {"count", qlonglong(in)}});
    }
    f.trash["all"] = all;
    f.trash["note"] = n == 0 ? QString("empty") : n == 1 ? QString("1 item") : QString::number(n) + " items";
    f.trash["exists"] = true;
    f.roots.append({"Trash", homeTrash() + "/files"});
    // what BArch Drop brings from the iPhone
    QFile drop(home + "/.config/barch/drop.json");
    if (drop.open(QIODevice::ReadOnly)) {
        QString dir = QJsonDocument::fromJson(drop.readAll()).object()["dir"].toString("~/Downloads/iPhone");
        if (dir.startsWith("~/")) dir = home + dir.mid(1);
        if (QFileInfo::exists(dir)) {
            QVariantMap p = place("iPhone", kPhone, dir);
            p["note"] = "received";
            f.network.append(p);
        }
    }
#endif
    return f;
}

void Places::refresh() {
    if (m_job && !m_job->stopped) return;          // a share that does not answer: one waiting is enough
    const JobPtr job = renew(m_job);
    pool()->start([this, job, home = home()] {
        Found f = look(home);
        Job::deliver(job, [this, job, f = std::move(f)] {
            job->stopped = true;
            const QVariantList pinned = basics();
            if (pinned == m_pinned && f.computer == m_computer && f.devices == m_devices && f.network == m_network && f.trash == m_trash) return;
            m_pinned = pinned;
            m_computer = f.computer;
            m_devices = f.devices;
            m_network = f.network;
            m_trash = f.trash;
            m_roots = f.roots;
            emit changed();
        });
    });
}

bool Places::isPinned(const QString &path) const {
    for (const QVariant &p : m_pinned) if (p.toMap()["path"] == path) return true;
    return false;
}

void Places::pin(const QString &path) {
    if (isPinned(path)) return;
    set("pins", pins() << path);
    m_pinned = basics();
    emit changed();
}

void Places::unpin(const QString &path) {
    QStringList p = pins();
    p.removeAll(path);
    set("pins", p);
    m_pinned = basics();
    emit changed();
}

QVariantList Places::crumbs(const QString &path) const {
    QVariantList out;
    for (const Crumb &c : files::crumbs(path, m_roots)) out.append(QVariantMap{{"label", c.label}, {"path", c.path}});
    return out;
}

QString Places::label(const QString &path) const {
    const auto c = files::crumbs(path, m_roots);
    return c.isEmpty() ? path : c.constLast().label;
}

QString Places::typed(const QString &text, const QString &here) const { return typedPath(text, here, home()); }

QStringList Places::complete(const QString &text, const QString &here) const {
    const qsizetype cut = std::max(text.lastIndexOf('/'), text.lastIndexOf('\\')) + 1;
    const QString dir = typedPath(text.left(cut), here, home()), start = fold(text.mid(cut));
    if (dir.startsWith("//")) return {};          // asking a server while someone types would hold the window
    QStringList out;
    for (QDirIterator it(dir, QDir::Dirs | QDir::NoDotAndDotDot | (start.startsWith('.') ? QDir::Hidden : QDir::Filter(0))); it.hasNext() && out.size() < 500;) {
        it.next();
        if (fold(it.fileName()).startsWith(start)) out << text.left(cut) + it.fileName() + '/';
    }
    out.sort(Qt::CaseInsensitive);
    return out.mid(0, 8);
}

QVariant Places::setting(const QString &key, const QVariant &fallback) const { return m_settings.value(key, fallback); }

void Places::set(const QString &key, const QVariant &given) {
    // a list from the page comes wrapped, and would be written as null
    const QVariant value = given.metaType() == QMetaType::fromType<QJSValue>() ? given.value<QJSValue>().toVariant() : given;
    if (m_settings.value(key) == value) return;
    m_settings[key] = value;
    QDir().mkpath(QFileInfo(statePath()).path());
    QSaveFile f(statePath());
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(QJsonObject::fromVariantMap(m_settings)).toJson());
    f.commit();
}

}  // namespace files
