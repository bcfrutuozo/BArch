#include "proc.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

namespace monitor {

bool parseStat(const QByteArray &text, Stat *out) {
    const qsizetype a = text.indexOf('('), b = text.lastIndexOf(')');
    if (a < 0 || b < a) return false;
    out->name = QString::fromUtf8(text.mid(a + 1, b - a - 1));
    const QList<QByteArray> f = text.mid(b + 2).split(' ');          // from the state on: the third field of the page
    if (f.size() < 20) return false;
    out->state = f[0].isEmpty() ? '?' : f[0][0];
    out->parent = f[1].toInt();
    out->ticks = f[11].toULongLong() + f[12].toULongLong();
    out->nice = f[16].toInt();
    out->threads = f[17].toInt();
    out->start = f[19].toULongLong();
    return true;
}
QList<Cpu> parseCpu(const QByteArray &text) {
    QList<Cpu> out;
    for (const QByteArray &line : text.split('\n')) {
        if (!line.startsWith("cpu")) break;
        const QList<QByteArray> f = line.simplified().split(' ');
        Cpu c;
        for (int i = 1; i < std::min<int>(f.size(), 9); ++i) { const quint64 v = f[i].toULongLong(); c.all += v; if (i != 4 && i != 5) c.busy += v; }          // idle and iowait
        out << c;
    }
    return out;
}
QHash<QByteArray, quint64> parseMem(const QByteArray &text) {
    QHash<QByteArray, quint64> out;
    for (const QByteArray &line : text.split('\n')) { const qsizetype c = line.indexOf(':'); if (c > 0) out[line.left(c)] = line.mid(c + 1).simplified().split(' ').first().toULongLong() * 1024; }
    return out;
}
Flow parseDisks(const QByteArray &text) {
    static const QRegularExpression whole("^(nvme\\d+n\\d+|sd[a-z]+|vd[a-z]+|mmcblk\\d+)$");
    Flow out;
    for (const QByteArray &line : text.split('\n')) {
        const QList<QByteArray> f = line.simplified().split(' ');
        if (f.size() < 10 || !whole.match(QString::fromLatin1(f[2])).hasMatch()) continue;
        out.in += f[5].toULongLong() * 512;
        out.out += f[9].toULongLong() * 512;
    }
    return out;
}
Flow parseNet(const QByteArray &text, const QStringList &cards) {
    Flow out;
    for (const QByteArray &line : text.split('\n')) {
        const qsizetype c = line.indexOf(':');
        if (c < 0 || !cards.contains(QString::fromUtf8(line.left(c).trimmed()))) continue;
        const QList<QByteArray> f = line.mid(c + 1).simplified().split(' ');
        if (f.size() > 8) { out.in += f[0].toULongLong(); out.out += f[8].toULongLong(); }
    }
    return out;
}
QList<Socket> parseSs(const QByteArray &text) {
    static const QRegularExpression pid("pid=(\\d+)"), in("bytes_received:(\\d+)"), sent("bytes_sent:(\\d+)");
    QList<Socket> out;
    for (const QByteArray &raw : text.split('\n')) {
        const QString line = QString::fromUtf8(raw);
        if (line.isEmpty()) continue;
        if (!line[0].isSpace()) {          // state, queues, here, there, users
            const QStringList f = line.simplified().split(' ');
            Socket s;
            s.id = f.value(3) + ' ' + f.value(4);
            for (auto i = pid.globalMatch(line); i.hasNext();) { const int p = i.next().captured(1).toInt(); if (!s.pids.contains(p)) s.pids << p; }
            out << s;
        } else if (!out.isEmpty()) {
            out.last().bytes = {in.match(line).captured(1).toULongLong(), sent.match(line).captured(1).toULongLong()};
        }
    }
    return out;
}

static QString unescape(const QString &s) {          // systemd's \x2d
    static const QRegularExpression hex("\\\\x([0-9a-f]{2})");
    QString out;
    qsizetype at = 0;
    for (auto i = hex.globalMatch(s); i.hasNext();) { const auto m = i.next(); out += s.mid(at, m.capturedStart() - at) + QChar(m.captured(1).toInt(nullptr, 16)); at = m.capturedEnd(); }
    return out + s.mid(at);
}
Owner ownerOf(const QString &cgroup) {
    const QString path = cgroup.trimmed().section("::", -1);
    if (path == "/" || path.isEmpty()) return {"kernel", "kernel"};
    QString last = path.section('/', -1);
    for (const QString &end : {".scope", ".service", ".slice"}) if (last.endsWith(end)) { last.chop(end.size()); break; }
    static const QRegularExpression tail("-([0-9a-f]{8}|\\d+)$"), at("@[^@]*$"), bus("^dbus-:[\\d.]+-");
    if (path.contains("/user@")) {
        if (last == "init" || path.endsWith(".service/init.scope")) return {"systemd", "session"};
        if (last.startsWith("wayland-wm@")) return {"Hyprland", "session"};
        const bool app = last.startsWith("app-");
        if (app) {
            last = last.mid(4);
            for (const QString &who : {"Hyprland-", "gnome-", "flatpak-"}) if (last.startsWith(who)) last = last.mid(who.size());
            last.remove(tail);
        }
        last.remove(bus);
        last.remove(at);
        return {unescape(last), app ? "app" : path.contains("/session.slice/") ? "session" : "service"};
    }
    if (path.contains("/session-")) return {"Login", "session"};
    last.remove(at);
    if (path.startsWith("/init.scope")) return {"systemd", "system"};
    return {unescape(last), "system"};
}

// what starts the others, and is not their program
static const QStringList kShells{"explorer", "svchost", "services", "winlogon", "userinit", "sihost", "taskhostw", "wininit", "smss", "csrss", "runtimebroker"};
static const QStringList kDesktop{"explorer", "dwm", "csrss", "winlogon", "userinit", "sihost", "fontdrvhost", "ctfmon", "taskhostw", "shellexperiencehost", "startmenuexperiencehost", "searchhost", "textinputhost", "applicationframehost", "shellhost", "lockapp", "logonui"};
int whose(const QHash<int, Kin> &all, int pid) {
    const auto folder = [](const QString &exe) { return exe.section('\\', 0, -2).toLower() + '\\'; };
    for (int i = 0; i < 64; ++i) {
        const Kin me = all.value(pid);
        const auto up = all.constFind(me.parent);
        if (!me.game.isEmpty() && (up == all.cend() || up->game != me.game)) return pid;
        if (up == all.cend() || me.parent == pid || up->start > me.start || up->session != me.session || me.session == 0) return pid;          // it ended, and the number is another's
        if (kShells.contains(up->name.toLower()) || kDesktop.contains(me.name.toLower())) return pid;
        if (me.window && me.name.compare(up->name, Qt::CaseInsensitive) != 0) {          // a window of its own, and not a piece of the one that started it
            const QString mine = folder(me.exe), theirs = folder(up->exe);
            if (me.name.startsWith("barch-") || (!mine.startsWith(theirs) && !theirs.startsWith(mine))) return pid;
        }
        pid = me.parent;
    }
    return pid;
}
QString kindOf(const Kin &k, bool app) {
    static const QStringList own{"system", "registry", "secure system", "memory compression", "memcompression"};
    const QString n = k.name.toLower();
    if (own.contains(n)) return "kernel";
    if (kDesktop.contains(n)) return "session";
    return k.session == 0 ? "system" : app ? "app" : "service";
}

QString pretty(const QString &id) {
    if (id == "qs") return "BArch's bar";
    const QStringList p = id.split('.');
    if (p.size() >= 3 && QStringList{"org", "com", "io", "net", "dev", "me", "app"}.contains(p.first())) return p.last();
    return id;
}
void Programs::add(const QString &id, const QByteArray &entry) {
    Program p;
    QString run;
    bool main = false;
    for (const QByteArray &raw : entry.split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.startsWith('[')) { if (main) break; main = line == "[Desktop Entry]"; continue; }
        if (!main) continue;
        if (line.startsWith("Name=")) p.name = line.mid(5);
        else if (line.startsWith("Icon=")) p.icon = line.mid(5);
        else if (line.startsWith("Exec=")) {
            for (const QString &w : line.mid(5).split(' ', Qt::SkipEmptyParts)) { if (w == "env" || w.contains('=')) continue; run = w.section('/', -1); run.remove('"'); break; }
        }
    }
    if (p.name.isEmpty()) return;
    if (!m_all.contains(id)) m_all[id] = p;
    if (!run.isEmpty() && !QStringList{"sh", "bash", "uwsm", "flatpak", "python3", "foot"}.contains(run) && !m_runs.contains(run)) m_runs[run] = p;
}
void Programs::read(const QStringList &dirs) {
    for (const QString &d : dirs) for (const QFileInfo &f : QDir(d).entryInfoList({"*.desktop"}, QDir::Files)) {
        QFile file(f.filePath());
        if (f.size() < 1 << 20 && file.open(QIODevice::ReadOnly)) add(f.completeBaseName(), file.readAll());
    }
}
QString acf(const QByteArray &text, const QString &key) {
    static const QRegularExpression pair("^\\s*\"([^\"]+)\"\\s+\"((?:[^\"\\\\]|\\\\.)*)\"", QRegularExpression::MultilineOption);
    for (const auto &m : pair.globalMatch(QString::fromUtf8(text))) if (m.captured(1) == key) return m.captured(2).replace("\\\\", "\\").replace("\\\"", "\"");
    return {};
}
void Programs::games(const QString &steam) {
    QStringList places{steam};
    QFile libraries(steam + "/steamapps/libraryfolders.vdf");
    if (libraries.open(QIODevice::ReadOnly)) for (const QByteArray &l : libraries.readAll().split('\n')) if (const QString p = acf(l, "path"); !p.isEmpty() && !places.contains(p)) places << p;
    for (const QString &p : std::as_const(places)) for (const QFileInfo &f : QDir(p + "/steamapps").entryInfoList({"appmanifest_*.acf"}, QDir::Files)) {
        QFile file(f.filePath());
        if (!file.open(QIODevice::ReadOnly)) continue;
        const QByteArray text = file.read(1 << 16);
        const QString id = acf(text, "appid"), name = acf(text, "name");
        if (id.isEmpty() || name.isEmpty()) continue;
        const QString own = "steam_icon_" + id;
        m_all["steam-app" + id] = {name, picture(own).isEmpty() ? QString("steam") : own};
    }
}
Program Programs::of(const QString &id) const { return m_all.contains(id) ? m_all[id] : m_runs.value(id); }
QString Programs::picture(const QString &icon) {
    if (icon.isEmpty()) return {};
    if (icon.startsWith('/')) return QFileInfo::exists(icon) ? icon : QString();
    const QString home = QDir::homePath() + "/.local/share/icons/hicolor/";
    for (const QString &p : {"/usr/share/icons/Papirus/64x64/apps/" + icon + ".svg", home + "scalable/apps/" + icon + ".svg", home + "256x256/apps/" + icon + ".png", "/usr/share/icons/hicolor/scalable/apps/" + icon + ".svg",
             "/usr/share/icons/hicolor/256x256/apps/" + icon + ".png", "/usr/share/icons/hicolor/128x128/apps/" + icon + ".png", "/usr/share/icons/hicolor/48x48/apps/" + icon + ".png", "/usr/share/pixmaps/" + icon + ".png"})
        if (QFileInfo::exists(p)) return p;
    return {};
}

}  // namespace monitor
