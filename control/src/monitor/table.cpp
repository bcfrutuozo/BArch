#include "table.h"
#include "background.h"

#include <QCollator>
#include <QCoreApplication>
#include <QDir>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>
#include <QtQml>


#include <algorithm>
#include <climits>
#include <utility>

namespace monitor {

// ---- the list
static double weight(const Use &u, const QString &by) {
    if (by == "memory") return u.memory;
    if (by == "gpu") return u.gpu * 1e12 + u.vram;
    if (by == "disk") return u.read + u.write;
    if (by == "net") return u.down + u.up;
    return u.cpu * 1e12 + u.memory;          // the same processor: by memory, not by luck
}
static void put(QVariantMap &m, const Use &u) { m["cpu"] = u.cpu; m["memory"] = u.memory; m["gpu"] = u.gpu; m["vram"] = u.vram; m["read"] = u.read; m["write"] = u.write; m["down"] = u.down; m["up"] = u.up; }
QString plain(const QString &name, const QString &command) {
    QStringList l = QProcess::splitCommand(command);
    if (l.isEmpty()) return {};
    const auto last = [](QString s) { const bool folder = s.size() > 1 && (s.endsWith('/') || s.endsWith('\\')); if (folder) s.chop(1); return s.mid(std::max(s.lastIndexOf('/'), s.lastIndexOf('\\')) + 1); };
    const auto value = [&](const QString &flag) { for (const QString &a : std::as_const(l)) if (a.startsWith(flag + '=')) return a.mid(flag.size() + 1); return QString(); };
    // the browsers, and everything made out of one
    if (last(l[0]).contains("crashpad", Qt::CaseInsensitive)) return "crash reports";
    if (const QString type = value("--type"); !type.isEmpty()) {
        if (type == "renderer") return l.contains("--extension-process") ? "extension" : "tab";
        if (type == "gpu-process") return "drawing";
        if (type == "zygote") return "starts the others";
        if (type == "utility") {
            const QString of = value("--utility-sub-type").section('.', 0, 0);
            static const QHash<QString, QString> known{{"network", "network"}, {"audio", "sound"}, {"storage", "storage"}, {"video_capture", "camera"}, {"media", "video"}, {"printing", "printing"}, {"data_decoder", "decoding"}, {"unzip", "unpacking"}};
            return known.value(of, of.isEmpty() ? "helper" : QString(of).replace('_', ' '));
        }
        return QString(type).replace('-', ' ');
    }
    if (l.contains("-contentproc")) {
        static const QHash<QString, QString> known{{"rdd", "video"}, {"socket", "network"}, {"gpu", "drawing"}, {"forkserver", "starts the others"}, {"utility", "helper"}};
        return known.value(l.last(), l.last());
    }
    QString first = last(l.takeFirst());
    if (first.startsWith('-')) first.remove(0, 1);          // a login shell
    // whoever runs a script is not what matters: the script is
    static const QRegularExpression runs("^(python[\\d.]*|bash|sh|zsh|node|perl|ruby|lua|luajit|pwsh|java|dotnet)(\\.exe)?$");
    if (runs.match(first).hasMatch()) {
        while (!l.isEmpty() && l[0].startsWith('-') && !QStringList{"-m", "-c", "-lc", "-jar"}.contains(l[0])) l.removeFirst();
        if (!l.isEmpty() && l[0].startsWith('-')) l.removeFirst();
        first = l.isEmpty() ? first : last(l.takeFirst());
    }
    QStringList out;
    if (first.compare(name, Qt::CaseInsensitive) && !first.startsWith(name, Qt::CaseInsensitive) && !(first.endsWith(".exe", Qt::CaseInsensitive) && !first.chopped(4).compare(name, Qt::CaseInsensitive))) out << first;
    for (const QString &a : std::as_const(l)) {
        const qsizetype eq = a.indexOf('=');
        out << (a.contains("://") ? a : eq > 0 && a.startsWith('-') ? a.left(eq + 1) + last(a.mid(eq + 1)) : a.startsWith('/') || a.startsWith("./") || a.startsWith('~') || a.mid(1).startsWith(":\\") ? last(a) : a);
        if (out.join(' ').size() > 160) break;
    }
    return out.join(' ').simplified();
}
static QVariantMap one(const Process &p, const Programs &programs) {
    const Program known = programs.of(p.owner.id);
    QVariantMap m{{"name", p.name}, {"about", plain(p.name, p.title)}, {"command", p.title}, {"pid", p.pid}, {"count", 1}, {"state", QString(QChar(p.stat.state))}, {"kind", p.owner.kind}, {"owner", p.owner.id}, {"user", userName(p.user)}, {"mine", mine(p)}, {"nice", p.stat.nice}, {"open", false}, {"icon", p.owner.icon.isEmpty() ? Programs::picture(known.icon) : p.owner.icon}};
    put(m, p.use);
    return m;
}

static bool lets(const Wish &wish, const Programs &programs, const Process &p) {
    for (const QString &w : wish.filter.split(' ', Qt::SkipEmptyParts))
        if (!p.name.contains(w, Qt::CaseInsensitive) && !p.title.contains(w, Qt::CaseInsensitive) && !p.owner.id.contains(w, Qt::CaseInsensitive) && QString::number(p.pid) != w && !p.owner.name.contains(w, Qt::CaseInsensitive) && !programs.of(p.owner.id).name.contains(w, Qt::CaseInsensitive)) return false;
    return true;
}
QList<Process> meant(const QList<Process> &all, const Programs &programs, const Wish &wish, const QString &key) {
    QList<Process> out;
    for (const Process &p : all) if (QString::number(p.pid) == key || (p.owner.kind + ':' + p.owner.id == key && lets(wish, programs, p))) out << p;
    return out;
}

QList<Row> arrange(const QList<Process> &all, const Programs &programs, const Wish &wish) {
    struct Group { QString key; Use use; QList<const Process *> in; };
    const auto wanted = [&](const Process &p) { return lets(wish, programs, p); };
    QCollator c;
    c.setCaseSensitivity(Qt::CaseInsensitive);
    const auto before = [&](const Use &a, const QString &an, const Use &b, const QString &bn) {
        if (wish.sort != "name") { const double x = weight(a, wish.sort), y = weight(b, wish.sort); if (x != y) return wish.down ? x > y : x < y; }
        const int n = c.compare(an, bn);
        return wish.sort == "name" && wish.down ? n > 0 : n < 0;
    };
    QList<Row> out;
    if (wish.flat) {
        QList<const Process *> l;
        for (const Process &p : all) if (wanted(p)) l << &p;
        std::stable_sort(l.begin(), l.end(), [&](const Process *a, const Process *b) { return before(a->use, a->name, b->use, b->name); });
        for (const Process *p : std::as_const(l)) out << Row{QString::number(p->pid), 0, one(*p, programs)};
        return out;
    }
    QHash<QString, int> where;
    QList<Group> groups;
    for (const Process &p : all) {
        if (!wanted(p)) continue;
        const QString key = p.owner.kind + ':' + p.owner.id;
        if (!where.contains(key)) { where[key] = int(groups.size()); groups << Group{key, {}, {}}; }
        Group &g = groups[where[key]];
        g.use.add(p.use);
        g.in << &p;
    }
    const auto name = [&](const Group &g) { const Owner &o = g.in.first()->owner; if (!o.name.isEmpty()) return o.name; const Program known = programs.of(o.id); return o.kind == "kernel" ? QString("Linux") : known.name.isEmpty() ? pretty(o.id) : known.name; };
    std::stable_sort(groups.begin(), groups.end(), [&](const Group &a, const Group &b) { return before(a.use, name(a), b.use, name(b)); });
    for (Group &g : groups) {
        const Process &first = *g.in.first();
        const bool open = wish.open.contains(g.key), kernel = first.owner.kind == "kernel";
        QVariantMap m = one(first, programs);
        m["name"] = name(g);
        m["pid"] = g.in.size() == 1 ? first.pid : 0;
        m["count"] = int(g.in.size());
        m["about"] = kernel ? "the kernel's own threads" : first.owner.kind == "app" ? (g.in.size() == 1 ? plain(first.name, first.title) : QString()) : first.owner.kind == "service" ? "in the background" : first.owner.kind == "session" ? "part of the desktop" : "service of the system";
        m["state"] = std::all_of(g.in.cbegin(), g.in.cend(), [](const Process *p) { return p->stat.state == 'T'; }) ? "T" : "S";
        m["open"] = open;
        m["command"] = g.in.size() == 1 ? first.title : QString();
        put(m, g.use);
        out << Row{g.key, 0, m};
        if (!open) continue;
        std::stable_sort(g.in.begin(), g.in.end(), [&](const Process *a, const Process *b) { return before(a->use, a->name, b->use, b->name); });
        for (const Process *p : std::as_const(g.in)) { QVariantMap r = one(*p, programs); r["icon"] = QString(); out << Row{QString::number(p->pid), 1, r}; }
    }
    return out;
}

// ---- the model
Table::Table(QObject *parent) : QAbstractListModel(parent), m_sampler(std::make_shared<Sampler>()), m_thread(new QThread), m_there(new QObject), m_timer(new QTimer(this)) {
#ifndef Q_OS_WIN          // there the sampler names them itself
    m_programs.read(QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation));
    m_programs.games(QDir::homePath() + "/.local/share/Steam");
#endif
    m_there->moveToThread(m_thread);
    connect(m_thread, &QThread::finished, m_there, &QObject::deleteLater);
    connect(m_thread, &QThread::finished, m_thread, &QObject::deleteLater);
    m_thread->start();
    connect(m_timer, &QTimer::timeout, this, &Table::ask);
}
Table::~Table() { *m_gone = true; m_thread->quit(); m_thread->wait(3000); }

void Table::setRunning(bool on) {
    if (on == running()) return;
    if (on) { m_timer->start(m_every); ask(); if (m_last.isEmpty()) QTimer::singleShot(400, this, &Table::ask); } else m_timer->stop();          // the second look comes soon: rates need two
    emit runningChanged();
}
void Table::setEvery(int ms) { if (ms < 250 || ms == m_every) return; m_every = ms; if (running()) m_timer->start(ms); emit wishChanged(); }
void Table::ask() {
    if (m_busy) return;
    m_busy = true;
    QMetaObject::invokeMethod(m_there, [this, gone = m_gone, s = m_sampler] {
        const Look l = s->look();
        QMetaObject::invokeMethod(qApp, [this, gone, l] { if (*gone) return; m_busy = false; take(l); }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

static void push(QVariantMap &past, const QString &name, double v, int most = 90) { QVariantList l = past[name].toList(); l << v; while (l.size() > most) l.removeFirst(); past[name] = l; }
void Table::take(const Look &l) {
    const bool first = m_last.isEmpty();
    m_last = l.all;
    int threads = 0;
    for (const Process &p : l.all) threads += p.stat.threads;
    m_machine = {{"load", l.load}, {"up", l.up}, {"processes", int(l.all.size())}, {"threads", threads}};
    if (!first) {          // the first look has no rates yet
        QHash<QString, Use> sums;
        for (const Process &p : l.all) { sums[p.owner.kind + ':' + p.owner.id].add(p.use); sums[QString::number(p.pid)].add(p.use); }
        QHash<QString, QVariantMap> kept;          // what ended is forgotten
        for (auto i = sums.cbegin(); i != sums.cend(); ++i) { QVariantMap h = m_history.value(i.key()); push(h, "cpu", i->cpu, 60); push(h, "memory", i->memory, 60); push(h, "gpu", i->gpu, 60); push(h, "disk", i->read + i->write, 60); push(h, "net", i->down + i->up, 60); kept[i.key()] = h; }
        m_history = kept;
    }
    put(arrange(m_last, m_programs, m_wish), m_held);
    emit changed();
}

// the rows change places: none is made again for having moved
void Table::put(QList<Row> rows, bool keep) {
    if (keep && m_rows.size() > 1) {          // the order it had, the new ones last
        QHash<QString, int> was;
        for (int i = 0; i < m_rows.size(); ++i) was[m_rows[i].key] = i;
        std::stable_sort(rows.begin(), rows.end(), [&](const Row &a, const Row &b) { return was.value(a.key, INT_MAX) < was.value(b.key, INT_MAX); });
    }
    QSet<QString> keys;
    for (const Row &r : std::as_const(rows)) keys << r.key;
    for (int i = int(m_rows.size()) - 1; i >= 0; --i) if (!keys.contains(m_rows[i].key)) { beginRemoveRows({}, i, i); m_rows.removeAt(i); endRemoveRows(); }
    for (int i = 0; i < rows.size(); ++i) {
        if (i < m_rows.size() && m_rows[i].key == rows[i].key) { if (m_rows[i].at != rows[i].at || m_rows[i].depth != rows[i].depth) { m_rows[i] = rows[i]; emit dataChanged(index(i), index(i)); } continue; }
        int from = -1;
        for (int j = i + 1; j < m_rows.size(); ++j) if (m_rows[j].key == rows[i].key) { from = j; break; }
        if (from < 0) { beginInsertRows({}, i, i); m_rows.insert(i, rows[i]); endInsertRows(); continue; }
        beginMoveRows({}, from, from, {}, i);
        m_rows.move(from, i);
        endMoveRows();
        m_rows[i] = rows[i];
        emit dataChanged(index(i), index(i));
    }
}
QVariant Table::data(const QModelIndex &i, int role) const {
    if (!i.isValid() || i.row() >= m_rows.size()) return {};
    if (role == Qt::UserRole + 1) return m_rows[i.row()].key;
    QVariantMap m = m_rows[i.row()].at;
    m["depth"] = m_rows[i.row()].depth;
    return m;
}
void Table::toggle(const QString &key) { if (!key.contains(':')) return; if (!m_wish.open.remove(key)) m_wish.open << key; again(); }
int Table::indexOf(const QString &key) const { for (int i = 0; i < m_rows.size(); ++i) if (m_rows[i].key == key) return i; return -1; }
QVariantMap Table::at(const QString &key) const {
    const int i = indexOf(key);
    if (i < 0) return {};
    QVariantMap m = m_rows[i].at;
    m["danger"] = danger(m["owner"].toString(), m["kind"].toString());
    return m;
}

void Table::details(const QString &key, const QJSValue &done) {
    const QList<Process> l = of(key);
    if (l.isEmpty()) return;
    auto held = std::make_shared<QJSValue>(done);
    files::pool()->start([this, gone = m_gone, l, held] {
        const QVariantList out = facts(l);
        QMetaObject::invokeMethod(qApp, [this, gone, held, out] { const QJSValue f = std::exchange(*held, {}); if (!*gone) f.call({qjsEngine(this)->toScriptValue(out)}); }, Qt::QueuedConnection);
    });
}
void Table::act(const QString &key, const QString &what, const QJSValue &done) {
    QList<Process> l = of(key);
    l.removeIf([&](const Process &p) { return p.owner.kind == "kernel" || (p.pid == int(QCoreApplication::applicationPid()) && what != "end"); });          // nor itself
    std::sort(l.begin(), l.end(), [](const Process &a, const Process &b) { return a.stat.start < b.stat.start; });          // the first one closes the others in good order
    done.call({monitor::act(l, what)});
    QTimer::singleShot(250, this, &Table::ask);
}

}  // namespace monitor
