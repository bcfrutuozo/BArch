#include "vault.h"
#include "core.h"
#include "sys.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QGuiApplication>
#include <QImage>
#include <QLocale>
#include <QMimeData>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>

namespace notes {

static bool readFile(const QString &path, QString *out) { QFile f(path); if (!f.open(QIODevice::ReadOnly)) return false; *out = QString::fromUtf8(f.readAll()); out->replace("\r\n", "\n"); return true; }
static bool writeFile(const QString &path, const QString &text, QString *error) {
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(text.toUtf8()) < 0 || !f.commit()) { *error = f.errorString(); return false; }
    return true;
}
template <class F> static void later(const std::shared_ptr<bool> &gone, F f) { QMetaObject::invokeMethod(qApp, [gone, f = std::move(f)] { if (!*gone) f(); }, Qt::QueuedConnection); }

Vault::Vault(QObject *parent) : QObject(parent), m_watch(new QFileSystemWatcher(this)), m_soon(new QTimer(this)) {
    m_writer.setMaxThreadCount(1);
    m_soon->setSingleShot(true);
    m_soon->setInterval(250);
    connect(m_soon, &QTimer::timeout, this, &Vault::look);
    connect(m_watch, &QFileSystemWatcher::directoryChanged, m_soon, qOverload<>(&QTimer::start));
    connect(m_watch, &QFileSystemWatcher::fileChanged, m_soon, qOverload<>(&QTimer::start));
    connect(this, &Vault::folderChanged, m_soon, qOverload<>(&QTimer::start));
}
Vault::~Vault() { *m_gone = true; m_writer.waitForDone(5000); }
void Vault::finish() { m_writer.waitForDone(5000); }
void Vault::setFolder(const QString &f) { if (f == m_folder) return; m_folder = f; m_all.clear(); m_ready = false; emit folderChanged(); }

Vault::Note Vault::read(const QString &path, const QString &root, const QString &text, qint64 when) {
    const QString name = QFileInfo(path).completeBaseName(), dir = QFileInfo(path).path();
    Note n{path, titleOf(text, name), files::fold(name + '\n' + text), text, dir.startsWith(root + '/') ? dir.mid(root.size() + 1) : QString(), when, tagsOf(text), linksOf(text), tasksOf(text)};
    return n;
}

void Vault::look() {
    QHash<QString, qint64> had;
    for (const Note &n : std::as_const(m_all)) had[n.path] = n.when;
    m_writer.start([this, gone = m_gone, shared = m_shared, root = m_folder, extra = m_extra, had, open = m_open] {
        QList<Note> fresh;
        QStringList there, dirs{root};
        const auto one = [&](const QFileInfo &f) {
            there << f.filePath();
            const qint64 when = f.lastModified().toMSecsSinceEpoch();
            if (had.value(f.filePath(), -1) == when || f.size() > 4 << 20) return;
            QString text;
            if (readFile(f.filePath(), &text)) fresh << read(f.filePath(), root, text, when);
        };
        QDirIterator it(root, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QFileInfo f = it.nextFileInfo();
            if (f.filePath().mid(root.size()).contains("/.")) continue;
            if (f.isDir()) { if (dirs.size() < 200) dirs << f.filePath(); } else if (f.suffix().compare("md", Qt::CaseInsensitive) == 0 || f.suffix().compare("txt", Qt::CaseInsensitive) == 0) one(f);
        }
        if (const QFileInfo f(extra); !extra.isEmpty() && f.isFile()) one(f);
        // the one on the screen was changed by somebody else
        QString outside;
        bool other = false;
        for (const Note &n : std::as_const(fresh)) if (n.path == open && shared->known.contains(open) && shared->known[open] != n.text) { shared->known[open] = outside = n.text; other = true; }
        later(gone, [this, root, fresh, there, dirs, open, other, outside] {
            if (root != m_folder) return;
            for (const Note &n : fresh) m_all[n.path] = n;
            for (auto i = m_all.begin(); i != m_all.end();) i = there.contains(i.key()) ? std::next(i) : m_all.erase(i);
            QStringList want;
            for (const QString &d : dirs) if (QFileInfo::exists(d)) want << d;
            if (!m_extra.isEmpty() && QFileInfo::exists(m_extra)) want << m_extra;
            for (const QString &w : std::as_const(want)) if (!m_watch->directories().contains(w) && !m_watch->files().contains(w)) m_watch->addPath(w);
            m_ready = true;
            arrange();
            if (other && open == m_open) emit opened(open, outside);
        });
    });
}

static QString said(qint64 ms) {
    const QDateTime t = QDateTime::fromMSecsSinceEpoch(ms);
    const qint64 days = t.date().daysTo(QDate::currentDate());
    return days <= 0 ? t.toString("HH:mm") : days == 1 ? "Yesterday" : days < 7 ? QLocale(QLocale::English).dayName(t.date().dayOfWeek()) : QLocale(QLocale::English).toString(t.date(), t.date().year() == QDate::currentDate().year() ? "d MMM" : "MMM yyyy");
}
void Vault::arrange() {
    QList<const Note *> l;
    QHash<QString, int> tags;
    for (const Note &n : std::as_const(m_all)) {
        for (const QString &t : n.tags) ++tags[t];
        if ((m_tag.isEmpty() || n.tags.contains(m_tag)) && found(n.folded, m_query)) l << &n;
    }
    const QString q = files::fold(m_query.trimmed());
    const auto rank = [&](const Note *n) { return (!q.isEmpty() && files::fold(n->title).contains(q) ? 4 : 0) + (m_pinned.contains(n->path) ? 2 : 0) + (n->path == m_extra ? 1 : 0); };
    std::sort(l.begin(), l.end(), [&](const Note *a, const Note *b) { const int x = rank(a), y = rank(b); return x != y ? x > y : a->when != b->when ? a->when > b->when : a->path < b->path; });
    m_list.clear();
    for (const Note *n : std::as_const(l)) m_list << QVariantMap{{"path", n->path}, {"title", n->path == m_extra ? "Quick Notes" : n->title}, {"about", n->path == m_extra && m_query.isEmpty() ? "The bar's, on Super+N" : excerpt(n->text, m_query)}, {"when", said(n->when)}, {"pinned", m_pinned.contains(n->path)}, {"quick", n->path == m_extra}, {"folder", n->folder}, {"done", n->tasks.done}, {"tasks", n->tasks.all}};
    m_tags.clear();
    QStringList names = tags.keys();
    std::sort(names.begin(), names.end(), [&](const QString &a, const QString &b) { return tags[a] != tags[b] ? tags[a] > tags[b] : a < b; });
    for (const QString &t : std::as_const(names)) m_tags << QVariantMap{{"name", t}, {"count", tags[t]}};
    emit listChanged();
}

void Vault::open(const QString &path) {
    m_open = path;
    m_writer.start([this, gone = m_gone, shared = m_shared, path] {
        QString text;
        readFile(path, &text);
        shared->known[path] = text;
        later(gone, [this, path, text] { if (path == m_open) emit opened(path, text); });
    });
}
void Vault::write(const QString &path, const QString &text) {
    m_writer.start([this, gone = m_gone, shared = m_shared, path, text] {
        QString now, error;
        const bool there = readFile(path, &now);
        if (there && now == text) { shared->known[path] = text; return; }
        QString beside;
        if (there && shared->known.contains(path) && now != shared->known[path]) {          // written by another program or machine since: both are kept
            const QFileInfo f(path);
            beside = kit::freeName(f.path() + '/' + f.completeBaseName() + " (other version " + QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm") + ")." + f.suffix());
            if (!writeFile(beside, now, &error)) { later(gone, [this, error] { emit told("It was not saved. " + error, true); }); return; }
        }
        const bool ok = writeFile(path, text, &error);
        if (ok) shared->known[path] = text;
        later(gone, [this, ok, error, beside] {
            if (!ok) emit told("It was not saved. " + error, true);
            else if (!beside.isEmpty()) emit told("It had been changed elsewhere too: that version is in “" + QFileInfo(beside).fileName() + "”", true);
            m_soon->start();
        });
    });
}
QString Vault::create(const QString &title) {
    const QString path = kit::freeName(m_folder + '/' + fileFor(title) + ".md");
    const QString text = title.isEmpty() ? QString() : "# " + title + "\n\n";
    m_open = path;
    m_made << path;
    m_writer.start([this, gone = m_gone, shared = m_shared, path, text] {
        QString error;
        const bool ok = writeFile(path, text, &error);
        shared->known[path] = text;
        later(gone, [this, ok, error, path, text] { if (!ok) emit told("It was not made. " + error, true); else if (path == m_open) emit opened(path, text); m_soon->start(); });
    });
    return path;
}
void Vault::settle(const QString &path, const QString &text) {
    if (path == m_extra || !path.startsWith(m_folder + '/')) return;
    const QFileInfo f(path);
    if (text.trimmed().isEmpty()) {          // nothing was written in it
        m_writer.start([this, gone = m_gone, path] { QString now; if (readFile(path, &now) && now.trimmed().isEmpty()) QFile::remove(path); later(gone, [this] { m_soon->start(); }); });
        return;
    }
    // a name given by hand, or by another program, is left alone: only one that was the title's follows it
    const QString was = m_all.contains(path) ? m_all[path].title : QString(), name = f.completeBaseName(), stem = QString(name).remove(QRegularExpression(" \\(\\d+\\)$"));
    const QString title = titleOf(text, name), want = fileFor(title);
    if (want == stem || (stem != "New note" && stem != fileFor(was) && !m_made.contains(path))) return;
    const QString to = kit::freeName(f.path() + '/' + want + '.' + f.suffix());
    QStringList linking;
    if (!was.isEmpty() && was != title) for (const Note &n : std::as_const(m_all)) for (const QString &l : n.links) if (n.path != path && l.compare(was, Qt::CaseInsensitive) == 0) { linking << n.path; break; }
    m_writer.start([this, gone = m_gone, shared = m_shared, path, to, was, title, linking] {
        if (!QFile::rename(path, to)) return;
        shared->known[to] = shared->known.take(path);
        for (const QString &p : linking) { QString t, error; if (readFile(p, &t)) { const QString n = relink(t, was, title); if (n != t && writeFile(p, n, &error) && shared->known.contains(p) && shared->known[p] == t) shared->known[p] = n; } }
        later(gone, [this, path, to] { if (m_open == path) m_open = to; if (m_made.removeAll(path)) m_made << to; if (m_pinned.contains(path)) { m_pinned.replace(m_pinned.indexOf(path), to); emit queryChanged(); } emit renamed(path, to); m_soon->start(); });
    });
}
void Vault::throwAway(const QString &path) {
    if (m_open == path) m_open.clear();
    m_writer.start([this, gone = m_gone, shared = m_shared, path] {
        const QString why = kit::toTrash({path});
        if (why.isEmpty()) shared->known.remove(path);
        later(gone, [this, why] { emit told(why.isEmpty() ? "Moved to the trash" : why, !why.isEmpty()); m_soon->start(); });
    });
}
QString Vault::byTitle(const QString &title) const {
    const QString want = title.trimmed();
    for (const Note &n : m_all) if (n.title.compare(want, Qt::CaseInsensitive) == 0) return n.path;
    for (const Note &n : m_all) if (QFileInfo(n.path).completeBaseName().compare(want, Qt::CaseInsensitive) == 0) return n.path;
    return {};
}
QVariantList Vault::linkedFrom(const QString &path) const {
    QVariantList out;
    if (!m_all.contains(path)) return out;
    const QString title = m_all[path].title, name = QFileInfo(path).completeBaseName();
    for (const Note &n : m_all) for (const QString &l : n.links) if (n.path != path && (l.compare(title, Qt::CaseInsensitive) == 0 || l.compare(name, Qt::CaseInsensitive) == 0)) { out << QVariantMap{{"path", n.path}, {"title", n.title}}; break; }
    return out;
}
QString Vault::keepPicture() {
    const QMimeData *m = QGuiApplication::clipboard()->mimeData();
    if (!m || !m->hasImage() || m->hasText()) return {};
    const QImage i = QGuiApplication::clipboard()->image();
    if (i.isNull()) return {};
    const QString name = "picture " + QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss") + ".png", dir = m_folder + "/attachments";
    m_writer.start([this, gone = m_gone, i, name, dir] { QDir().mkpath(dir); if (!i.save(dir + '/' + name)) later(gone, [this] { emit told("The picture was not saved", true); }); });
    return "![picture](attachments/" + QString(name).replace(' ', "%20") + ")";
}

QVariantMap Vault::edit(const QString &what, const QString &text, int from, int to, const QString &mark) const {
    const Edit e = what == "enter" ? enter(text, from) : what == "indent" ? indent(text, from, to, false) : what == "back" ? indent(text, from, to, true) : what == "tick" ? tick(text, from) : what == "heading" ? heading(text, from) : wrap(text, from, to, mark);
    return {{"any", e.any}, {"from", e.from}, {"to", e.to}, {"with", e.with}, {"cursor", e.cursor}, {"end", e.end}};
}
QString Vault::linkAt(const QString &text, int at) const {
    static const QRegularExpression link("\\[\\[[^\\]\\n]+\\]\\]|\\]\\([^)\\n]+\\)|https?://[^\\s)>\\]]+");
    const int a = int(text.lastIndexOf('\n', std::max(0, at - 1))) + 1;
    const qsizetype b = text.indexOf('\n', at);
    for (auto i = link.globalMatch(text.mid(a, (b < 0 ? text.size() : b) - a)); i.hasNext();) {
        const auto m = i.next();
        if (at < a + m.capturedStart() || at > a + m.capturedEnd()) continue;
        const QString s = m.captured();
        return s.startsWith("[[") ? s.section('|', 0, 0).remove("]]") : s.startsWith("](") ? s.mid(2).chopped(1) : s;
    }
    return {};
}
int Vault::words(const QString &text) const { static const QRegularExpression w("[\\p{L}\\p{N}][\\p{L}\\p{N}'’-]*"); int n = 0; for (auto i = w.globalMatch(text); i.hasNext(); i.next()) ++n; return n; }

}  // namespace notes
