#include "folder.h"
#include "archive.h"
#include "core.h"
#include "engine/disk.h"
#include "icons.h"
#include "trash.h"

#include <QCollator>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QProcess>
#include <QStorageInfo>

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <functional>
#include <thread>
#include <utility>
#include <vector>

namespace files {

// the same on both systems: a name with a dot is hidden on Windows too, and Windows' own folders on a disk both use are on Linux
static bool isHidden(const QFileInfo &f) {
    const QString n = f.fileName();
    return f.isHidden() || n.startsWith('.') || n == "$RECYCLE.BIN" || n == "System Volume Information";
}

static Entry entryOf(const QFileInfo &f) {
    Entry e;
    e.name = f.fileName();
    e.path = f.filePath();
    e.dir = f.isDir();
    e.link = f.isSymLink();
    e.hidden = isHidden(f);
    e.size = e.dir ? 0 : f.size();
    e.modified = f.lastModified();
    return e;
}

QList<Entry> listFolder(const QString &path, QString *error) {
    const QFileInfo info(path);
    QList<Entry> out;
    if (!info.exists()) *error = "This folder does not exist any more";
    else if (!info.isDir()) *error = "This is not a folder";
    else if (!info.isReadable()) *error = "You have no permission to see this folder";
    if (!error->isEmpty()) return out;
    QDirIterator it(path, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    while (it.hasNext()) {
        it.next();
        if (it.fileName().startsWith(".~barch-")) continue;          // a copy on its way
        out.append(entryOf(it.fileInfo()));
    }
    // in the trash what matters is where each was, and when it left
    if (const QString trash = info.path(); info.fileName() == "files" && isTrash(trash))
        for (Entry &e : out) {
            const Origin o = origin(trash, e.name);
            if (o.path.isEmpty()) continue;
            e.where = QFileInfo(o.path).path();
            if (o.when.isValid()) e.modified = o.when;
        }
    return out;
}

void sortEntries(QList<Entry> &list, const QString &key, bool descending) {
    QCollator by;
    by.setNumericMode(true);
    by.setCaseSensitivity(Qt::CaseInsensitive);
#ifdef Q_OS_WIN
    // Qt compares Windows' sort keys wrongly ("0" after "10", "ação" before "A"): the names themselves, there
    struct Key { const QCollator *by; QString name; int compare(const Key &o) const { return by->compare(name, o.name); } };
    const auto keyOf = [&by](const QString &name) { return Key{&by, name}; };
#else
    using Key = QCollatorSortKey;
    const auto keyOf = [&by](const QString &name) { return by.sortKey(name); };
#endif
    std::vector<std::pair<Key, Entry>> keyed;
    keyed.reserve(list.size());
    for (Entry &e : list) keyed.emplace_back(keyOf(e.name), std::move(e));
    std::stable_sort(keyed.begin(), keyed.end(), [&](const auto &a, const auto &b) {
        const bool room = key == "room";
        if (!room && a.second.dir != b.second.dir) return a.second.dir;          // folders first, whatever the order
        int c = 0;
        if (key == "modified") c = a.second.modified < b.second.modified ? -1 : b.second.modified < a.second.modified ? 1 : 0;
        else if (room) { const qint64 x = a.second.dir ? a.second.room : a.second.size, y = b.second.dir ? b.second.room : b.second.size; c = x < y ? -1 : y < x ? 1 : 0; }
        else if (key == "size") {
            const qint64 x = a.second.dir ? a.second.children : a.second.size, y = b.second.dir ? b.second.children : b.second.size;
            c = x < y ? -1 : y < x ? 1 : 0;
        }
        if (!c) { c = a.first.compare(b.first); return key == "name" && descending ? c > 0 : c < 0; }
        return descending ? c > 0 : c < 0;
    });
    for (qsizetype i = 0; i < list.size(); ++i) list[i] = std::move(keyed[i].second);
}

Folder::Folder(QObject *parent) : QAbstractListModel(parent) {
    m_changed.setSingleShot(true);
    m_changed.setInterval(250);          // a build writes hundreds of files at once
    connect(&m_changed, &QTimer::timeout, this, [this] { load(true); });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { if (!m_changed.isActive()) m_changed.start(); });
    m_sorting.setSingleShot(true);
    m_sorting.setInterval(200);          // folders come in by the dozen
    connect(&m_sorting, &QTimer::timeout, this, [this] { if (m_measuring && !results()) { rebuild(); emit summaryChanged(); } });
    connect(this, &Folder::selectionChanged, this, &Folder::summaryChanged);
    connect(this, &Folder::countChanged, this, &Folder::summaryChanged);
}

Folder::~Folder() {
    for (const JobPtr &j : {m_listing, m_counting, m_git, m_looking, m_adding}) if (j) j->stopped = true;
}

QHash<int, QByteArray> Folder::roleNames() const {
    return {{Name, "name"}, {Path, "path"}, {Dir, "dir"}, {Link, "link"}, {Size, "size"}, {Modified, "modified"}, {Icon, "icon"}, {Glyph, "glyph"},
            {Tag, "tag"}, {Where, "where"}, {Text, "line"}, {Kind, "kind"}, {Stamp, "stamp"}, {Picked, "picked"}, {Dim, "dim"}, {Part, "part"}};
}

QVariant Folder::data(const QModelIndex &index, int role) const {
    if (index.row() < 0 || index.row() >= m_rows.size()) return {};
    const Entry &e = m_rows[index.row()];
    switch (role) {
    case Qt::DisplayRole:
    case Name: return e.name;
    case Path: return e.path;
    case Dir: return e.dir;
    case Link: return e.link;
    case Part: { const qint64 n = e.dir ? e.room : e.size; return m_measuring && m_most > 0 && n > 0 ? double(n) / double(m_most) : 0.0; }
    case Size: if (m_measuring && e.dir) return e.room < 0 ? QString("…") : sizeText(e.room);
        return !e.dir ? sizeText(e.size) : e.children < 0 ? QString() : e.children == 1 ? QString("1 item") : QString::number(e.children) + " items";
    case Modified: return whenText(e.modified, QDateTime::currentDateTime());
    case Icon: return e.dir ? folderLook(e.path).icon : fileLook(e.name).icon;
    case Glyph: return e.dir ? folderLook(e.path).glyph : fileLook(e.name).glyph;
    case Tag: return !results() ? m_tags.value(e.name) : QString();
    case Where: return e.where;
    case Text: return e.line;
    case Kind: return e.dir ? QString("folder") : kindOf(e.name);
    case Stamp: return e.modified.toSecsSinceEpoch();
    case Picked: return m_picked.contains(e.path);
    case Dim: return e.hidden;
    }
    return {};
}

bool Folder::canUp() const { return !m_path.isEmpty() && !QDir(m_path).isRoot(); }

// ---- where it is

void Folder::open(const QString &to) {
    const QString path = QDir::cleanPath(to);
    if (path.isEmpty()) return;
    const QFileInfo f(path);
    if (to.endsWith('/') && f.isFile() && isArchive(f.fileName())) { enter(path); return; }          // "a.zip/": into it
    if (f.exists() && !f.isDir()) {
        if (isHidden(f) && !m_hidden) { m_hidden = true; emit orderChanged(); }
        go(f.path(), path, true);
    } else go(path, {}, true);
}

void Folder::enter(const QString &archive) { go(QDir::cleanPath(archive), {}, true); }

void Folder::back() { if (canBack()) { const QString from = m_path; --m_at; go(m_history[m_at], from, false); } }
void Folder::forward() { if (canForward()) { ++m_at; go(m_history[m_at], {}, false); } }
void Folder::up() {
    if (!canUp()) return;
    const QString from = m_path;
    if (!m_packed.isEmpty()) { go(QDir::cleanPath(m_path + "/.."), from, true); return; }
    QDir d(m_path);
    // one that is gone goes up to the closest that is there
    d.setPath(QDir::cleanPath(m_path + "/.."));
    while (!d.exists() && !d.isRoot()) d.setPath(QDir::cleanPath(d.path() + "/.."));
    go(d.path(), from, true);
}

void Folder::go(const QString &path, const QString &select, bool remember) {
    m_query.clear();
    if (!m_filter.empty()) { m_filter = {}; emit filterChanged(); }
    m_searching = false;
    m_found.clear();
    if (m_looking) m_looking->stopped = true;
    m_select = select;
    if (path == m_path) {          // already here: only the selection, or the rows a search hid
        rebuild();
        emit stateChanged();
        load(true);
        return;
    }
    if (remember) {
        m_history = m_history.mid(0, m_at + 1);
        m_history.append(path);
        m_at = int(m_history.size()) - 1;
    }
    if (!m_watcher.directories().isEmpty()) m_watcher.removePaths(m_watcher.directories());
    m_path = path;
    m_picked.clear();
    m_current = m_anchor = -1;
    m_tags.clear();
    emit pathChanged();
    emit selectionChanged();
    load(false);
}

void Folder::refresh() { load(true); }

void Folder::reveal(const QStringList &paths) {
    m_reveal = QSet<QString>(paths.cbegin(), paths.cend());
    if (!results()) load(true); else m_reveal.clear();
}

void Folder::load(bool again) {
    if (m_path.isEmpty()) return;
    const JobPtr job = renew(m_listing);
    if (m_counting) m_counting->stopped = true;
    if (!again) {
        m_loading = true;
        m_error.clear();
        emit stateChanged();
        beginResetModel();          // the old folder's files must not be clicked while the new one is read
        m_all.clear();
        m_rows.clear();
        endResetModel();
        emit countChanged();
    }
    pool()->start([this, job, again, path = m_path] {
        QString error, packed;
        QList<Entry> list;
        if (!QFileInfo(path).isDir()) packed = within(path).file;
        if (!packed.isEmpty()) {
            const QList<Packed> all = packedList(packed, &error, job->stopped);
            for (const Packed &p : packedIn(all, path.mid(packed.size() + 1))) {
                Entry e;
                e.name = p.name;
                e.path = path + '/' + p.name;
                e.dir = p.dir;
                e.link = p.link;
                e.hidden = p.name.startsWith('.');
                e.size = p.size;
                e.modified = p.modified;
                list.append(e);
            }
        } else list = listFolder(path, &error);
        const bool network = isNetwork(QString::fromLatin1(QStorageInfo(path).fileSystemType())) || path.startsWith("//");
        Job::deliver(job, [this, list = std::move(list), error, again, network, packed]() mutable { loaded(std::move(list), error, again, network, packed); });
    });
}

void Folder::loaded(QList<Entry> list, const QString &error, bool again, bool network, const QString &packed) {
    m_loading = false;
    m_packed = packed;
    m_error = error;
    if (error.isEmpty() && !network && packed.isEmpty() && m_watcher.directories().isEmpty()) m_watcher.addPath(m_path);
    if (again) {          // the counts stay in sight until they are counted again
        QHash<QString, Entry> known;
        for (const Entry &e : std::as_const(m_all)) if (e.children >= 0 || e.room >= 0) known.insert(e.path, e);
        for (Entry &e : list) if (e.dir) if (const auto it = known.constFind(e.path); it != known.cend()) { e.children = it->children; e.room = it->room; }
    }
    m_all = std::move(list);
    if (!results()) rebuild();
    m_select.clear();
    emit stateChanged();
    if (!packed.isEmpty()) return;
    countFolders(network);
    readGit(network);
    if (m_measuring) measure();
}

void Folder::rebuild() {
    QList<Entry> rows;
    for (const Entry &e : std::as_const(m_all)) if ((m_hidden || !e.hidden) && wanted(e)) rows.append(e);
    m_most = 0;
    if (m_measuring) for (const Entry &e : std::as_const(rows)) m_most = std::max(m_most, e.dir ? e.room : e.size);
    if (m_measuring) sortEntries(rows, "room", true); else sortEntries(rows, m_key, m_descending);
    show(std::move(rows));
    if (!m_reveal.isEmpty() && !m_loading) {
        int first = -1;
        QSet<QString> here;
        for (int i = 0; i < m_rows.size(); ++i) if (m_reveal.contains(m_rows[i].path)) { here.insert(m_rows[i].path); if (first < 0) first = i; }
        m_reveal.clear();
        if (first >= 0) { m_picked = here; m_current = m_anchor = first; selected(); }
    }
    if (m_select.isEmpty() || m_loading) return;
    for (int i = 0; i < m_rows.size(); ++i)
        if (m_rows[i].path == m_select) { pick(i); m_select.clear(); break; }
}

void Folder::show(QList<Entry> rows) {
    const QString here = currentPath(), anchor = m_anchor >= 0 && m_anchor < m_rows.size() ? m_rows[m_anchor].path : QString();
    QHash<QString, int> now;
    for (int i = 0; i < rows.size(); ++i) now.insert(rows[i].path, i);
    // what is left of the old rows, still in the new order?
    int last = -1, gone = 0;
    bool ordered = true;
    for (const Entry &e : std::as_const(m_rows)) {
        const auto it = now.constFind(e.path);
        if (it == now.cend()) { ++gone; continue; }
        if (*it < last) { ordered = false; break; }
        last = *it;
    }
    const qsizetype changes = gone + rows.size() - (m_rows.size() - gone);
    if (!ordered || m_rows.isEmpty() || changes > 200) {
        beginResetModel();
        m_rows = std::move(rows);
        endResetModel();
    } else {
        for (int i = int(m_rows.size()) - 1; i >= 0; --i) {
            if (now.contains(m_rows[i].path)) continue;
            beginRemoveRows({}, i, i);
            m_rows.removeAt(i);
            endRemoveRows();
        }
        for (int i = 0; i < rows.size(); ++i) {
            if (i < m_rows.size() && m_rows[i].path == rows[i].path) { m_rows[i] = rows[i]; continue; }
            beginInsertRows({}, i, i);
            m_rows.insert(i, rows[i]);
            endInsertRows();
        }
        if (!m_rows.isEmpty()) emit dataChanged(index(0), index(int(m_rows.size()) - 1));
    }
    m_picked.removeIf([&](const QString &p) { return !now.contains(p); });
    m_current = now.value(here, -1);
    m_anchor = now.value(anchor, -1);
    emit countChanged();          // also when only what is kept hidden changed
    emit selectionChanged();
}

void Folder::countFolders(bool network) {
    const JobPtr job = renew(m_counting);
    if (network) return;          // a round trip each: not worth it for a number
    QStringList dirs;
    for (const Entry &e : std::as_const(m_all)) if (e.dir && !e.link) dirs << e.path;
    if (dirs.isEmpty()) return;
    pool()->start([this, job, dirs] {
        QHash<QString, int> counts;
        for (const QString &d : dirs) {
            if (job->stopped) return;
            int n = 0;
            if (!QFileInfo(d).isReadable()) continue;
            for (QDirIterator it(d, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System | QDir::Hidden); it.hasNext(); it.next()) ++n;
            counts.insert(d, n);
        }
        Job::deliver(job, [this, counts] {
            for (QList<Entry> *l : {&m_all, &m_rows})
                for (Entry &e : *l) if (e.dir) e.children = counts.value(e.path, e.children);
            if (m_key == "size" && !m_measuring && !results()) rebuild();
            else if (!m_rows.isEmpty()) emit dataChanged(index(0), index(int(m_rows.size()) - 1), {Size});
        });
    });
}

void Folder::readGit(bool network) {
    const JobPtr job = renew(m_git);
    if (network || !m_error.isEmpty()) return;
    pool()->start([this, job, path = m_path] {
        QDir top(path);
        while (!QFileInfo::exists(top.filePath(".git"))) if (top.isRoot() || !top.cdUp()) return;
        const QString root = top.absolutePath();
        const QString prefix = path == root ? QString() : path.mid(root.size() + (root.endsWith('/') ? 0 : 1)) + '/';
        QProcess git;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("GIT_OPTIONAL_LOCKS", "0");          // never in the way of a git someone is using
        git.setProcessEnvironment(env);
        // looking at a folder must not run what its repository configures
        git.start("git", {"-C", path, "-c", "core.fsmonitor=false", "status", "--porcelain", "-z", "--untracked-files=normal", "--ignore-submodules", "--", "."});
        if (!git.waitForFinished(8000) || git.exitCode() != 0) { git.kill(); git.waitForFinished(500); return; }
        const auto tags = gitTags(git.readAllStandardOutput(), prefix);
        Job::deliver(job, [this, tags] {
            if (tags == m_tags) return;
            m_tags = tags;
            if (!m_rows.isEmpty()) emit dataChanged(index(0), index(int(m_rows.size()) - 1), {Tag});
        });
    });
}

// ---- order

void Folder::setHidden(bool on) {
    if (on == m_hidden) return;
    m_hidden = on;
    emit orderChanged();
    if (!results()) rebuild();
    else search(m_query, m_inside);
}

void Folder::setOnly(const QStringList &only) {
    if (only == m_only) return;
    m_only = only;
    emit filterChanged();
    if (!results()) rebuild(); else search(m_query, m_inside);
}

static bool fits(const QStringList &only, const QString &name, bool dir) {
    if (only.isEmpty() || dir) return true;
    static const QMimeDatabase db;
    for (const QString &o : only) {
        if (!o.contains('/')) { if (QDir::match(o, name)) return true; continue; }
        const QMimeType m = db.mimeTypeForFile(name, QMimeDatabase::MatchExtension);
        if (o.endsWith("/*") ? m.name().startsWith(o.chopped(1)) : m.inherits(o)) return true;
    }
    return false;
}
bool Folder::wanted(const Entry &e) const { return fits(m_only, e.name, e.dir); }

void Folder::setDeep(bool on) {
    if (on == m_deep) return;
    m_deep = on;
    emit filterChanged();
    if (results()) search(m_query, m_inside);
}

void Folder::setFilter(const QString &key, const QString &value) {
    Filter f = m_filter;
    (key == "type" ? f.type : key == "size" ? f.size : f.when) = value;
    if (f == m_filter) return;
    const QString query = m_query;
    m_filter = f;
    emit filterChanged();
    if (query.isEmpty() && f.empty()) { m_query = " "; clearSearch(); }          // back to the folder
    else search(query, m_inside);
}

// ---- what takes room

void Folder::setMeasuring(bool on) {
    if (on == m_measuring) return;
    m_measuring = on;
    if (!on && m_adding) m_adding->stopped = true;
    emit orderChanged();
    if (!results()) rebuild();
    if (on && !m_loading && m_packed.isEmpty()) measure();
    emit summaryChanged();
}

// everything under `dir`, of its own disk: another one mounted inside takes its room elsewhere
static qint64 addUp(const std::filesystem::path &dir, uint64_t mount, const std::atomic<bool> &stop) {
    engine::Error e;
    qint64 sum = 0;
    for (const auto &n : engine::disk::names(dir, e)) {
        if (stop) return sum;
        const engine::Info i = engine::disk::look(dir / n, e);
        if (i.kind == engine::Kind::File) sum += qint64(i.size > (1 << 20) ? i.used : i.size);          // with holes, what is really there
        else if (i.kind == engine::Kind::Dir && i.mount == mount) sum += addUp(dir / n, mount, stop);
    }
    return sum;
}

void Folder::measure() {
    const JobPtr job = renew(m_adding);
    auto dirs = std::make_shared<QStringList>();
    for (const Entry &e : std::as_const(m_all)) if (e.dir && !e.link) *dirs << e.path;
    if (dirs->isEmpty()) return;
    auto next = std::make_shared<std::atomic<int>>(0);
    for (int t = 0; t < std::min<int>(6, int(dirs->size())); ++t)
        pool()->start([this, job, dirs, next] {
            for (int i; !job->stopped && (i = (*next)++) < dirs->size();) {
                const QString path = dirs->at(i);
                const std::filesystem::path at(path.toStdU16String());
                engine::Error e;
                const qint64 sum = addUp(at, engine::disk::look(at, e).mount, job->stopped);
                Job::deliver(job, [this, path, sum] {
                    for (Entry &e : m_all) if (e.path == path) e.room = sum;
                    if (!results()) { m_most = -1; if (!m_sorting.isActive()) m_sorting.start(); }
                });
            }
        });
}

void Folder::sortBy(const QString &key) { order(key, key == m_key ? !m_descending : key != "name"); }

void Folder::order(const QString &key, bool descending) {
    if (key == m_key && descending == m_descending && !m_measuring) return;
    m_key = key;
    m_descending = descending;
    if (m_measuring) { m_measuring = false; if (m_adding) m_adding->stopped = true; emit summaryChanged(); }
    emit orderChanged();
    if (!results()) rebuild();
    else { QList<Entry> rows = m_found; sortEntries(rows, m_key, m_descending); show(rows); }
}

// ---- searching

static constexpr int kMostFound = 5000;
static constexpr qint64 kMostRead = 32 << 20;          // a longer file is no text to look into

// walks everything under `root`; `each` says whether to go on
static void walk(const QString &root, bool hidden, bool deep, const JobPtr &job, const std::function<bool(const QFileInfo &)> &each) {
    static const QStringList kernel{"/proc", "/sys", "/dev", "/run"};
    std::deque<QString> dirs{root};
    while (!dirs.empty()) {
        const QString dir = dirs.front();
        dirs.pop_front();
        QDirIterator it(dir, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System | (hidden ? QDir::Hidden : QDir::Filter(0)));
        while (it.hasNext()) {
            if (job->stopped) return;
            it.next();
            const QFileInfo f = it.fileInfo();
            if (!hidden && isHidden(f)) continue;
            if (!each(f)) return;
            if (!deep || !f.isDir() || f.isSymLink() || f.isJunction() || f.fileName() == ".git" || (dir == "/" && kernel.contains(f.filePath()))) continue;
            dirs.push_back(f.filePath());
        }
    }
}

void Folder::search(const QString &query, bool inside) {
    const QString q = query.trimmed();
    if (q.isEmpty() && m_filter.empty()) return clearSearch();
    if (q.isEmpty()) inside = false;
    const JobPtr job = renew(m_looking);
    m_query = q;
    m_inside = inside;
    m_searching = true;
    m_found.clear();
    m_picked.clear();
    m_current = m_anchor = -1;
    beginResetModel();
    m_rows.clear();
    endResetModel();
    emit countChanged();
    emit selectionChanged();
    emit stateChanged();

    pool()->start([this, job, q, inside, root = m_path, hidden = m_hidden, deep = m_deep, filter = m_filter, only = m_only, packed = m_packed, now = QDateTime::currentDateTime()] {
        std::mutex lock;
        QList<Entry> batch;
        int total = 0;
        QElapsedTimer since;
        since.start();
        const auto flush = [&] {          // with the lock held
            if (batch.isEmpty()) return;
            Job::deliver(job, [this, rows = std::exchange(batch, {})] {
                const int first = int(m_rows.size());
                beginInsertRows({}, first, first + int(rows.size()) - 1);
                m_rows += rows;
                endInsertRows();
                m_found += rows;
                emit countChanged();
            });
            since.restart();
        };
        const auto lets = [&](const QString &name, bool dir, qint64 size, const QDateTime &modified) { return fits(only, name, dir) && (filter.empty() || passes(filter, dir ? QString("folder") : kindOf(name), name, size, modified, now)); };
        const auto place = [&](const QString &dir) { return dir == root ? QString() : dir.mid(root.endsWith('/') ? root.size() : root.size() + 1); };
        if (!packed.isEmpty()) {          // in an archive only the names are at hand
            QString error;
            const QString start = root == packed ? QString() : root.mid(packed.size() + 1) + '/';
            for (const Packed &p : packedList(packed, &error, job->stopped)) {
                const QString name = p.name.section('/', -1);
                if (inside || !p.name.startsWith(start) || p.name == start.chopped(1) || (!deep && p.name.indexOf('/', start.size()) >= 0) || !(q.isEmpty() || nameMatches(name, q)) || !lets(name, p.dir, p.size, p.modified)) continue;
                Entry e;
                e.name = name;
                e.path = packed + '/' + p.name;
                e.dir = p.dir;
                e.size = p.size;
                e.modified = p.modified;
                e.where = place(QFileInfo(e.path).path());
                if (++total > kMostFound) break;
                batch.append(e);
            }
        }
        const auto found = [&](const QFileInfo &f, const QString &line) {
            Entry e = entryOf(f);
            const QString dir = f.path();
            e.where = place(dir);
            e.line = line;
            const std::lock_guard held(lock);
            if (++total > kMostFound) return;
            batch.append(e);
            if (since.elapsed() > 120) flush();
        };
        if (!packed.isEmpty()) {
        } else if (!inside) {
            walk(root, hidden, deep, job, [&](const QFileInfo &f) {
                if ((q.isEmpty() || nameMatches(f.fileName(), q)) && ((filter.empty() && only.isEmpty()) || lets(f.fileName(), f.isDir(), f.size(), f.lastModified()))) found(f, {});
                const std::lock_guard held(lock);
                return total < kMostFound;
            });
        } else {
            std::deque<QFileInfo> queue;
            std::condition_variable work, room;
            bool done = false;
            std::vector<std::thread> readers;
            const auto read = [&] {
                for (;;) {
                    QFileInfo f;
                    {
                        std::unique_lock held(lock);
                        work.wait(held, [&] { return done || !queue.empty(); });
                        if (queue.empty()) return;
                        f = queue.front();
                        queue.pop_front();
                    }
                    room.notify_one();
                    if (job->stopped) continue;
                    QFile file(f.filePath());
                    if (!file.open(QIODevice::ReadOnly)) continue;
                    QByteArray data = file.read(8192);
                    if (looksBinary(data)) continue;
                    data += file.readAll();
                    if (const Line l = findInText(data, q); l.found) found(f, QString::number(l.number) + ":  " + l.text);
                }
            };
            const int threads = std::clamp(int(std::thread::hardware_concurrency()) / 2, 1, 12);
            for (int i = 0; i < threads; ++i) readers.emplace_back(read);
            walk(root, hidden, deep, job, [&](const QFileInfo &f) {
                // plain files only: reading a pipe would wait for ever
                if (!f.isFile() || f.isSymLink() || f.size() == 0 || f.size() > kMostRead || !lets(f.fileName(), false, f.size(), f.lastModified())) return true;
                std::unique_lock held(lock);
                room.wait(held, [&] { return queue.size() < 512; });
                queue.push_back(f);
                held.unlock();
                work.notify_one();
                held.lock();
                return total < kMostFound;
            });
            { const std::lock_guard held(lock); done = true; }
            work.notify_all();
            for (std::thread &t : readers) t.join();
        }
        { const std::lock_guard held(lock); flush(); }
        Job::deliver(job, [this] {
            m_searching = false;
            QList<Entry> rows = m_found;
            sortEntries(rows, m_key, m_descending);
            show(rows);
            emit stateChanged();
            emit summaryChanged();
        });
    });
}

void Folder::clearSearch() {
    if (m_looking) m_looking->stopped = true;
    if (!results()) return;
    m_query.clear();
    if (!m_filter.empty()) { m_filter = {}; emit filterChanged(); }
    m_searching = false;
    m_found.clear();
    rebuild();
    emit stateChanged();
    emit summaryChanged();
}

// ---- selection

QVariantMap Folder::at(int row) const {
    QVariantMap out;
    if (row < 0 || row >= m_rows.size()) return out;
    const auto names = roleNames();
    for (auto it = names.cbegin(); it != names.cend(); ++it) out.insert(QString::fromLatin1(it.value()), data(index(row), it.key()));
    return out;
}

void Folder::selected() {
    if (!m_rows.isEmpty()) emit dataChanged(index(0), index(int(m_rows.size()) - 1), {Picked});
    emit selectionChanged();
}

void Folder::pick(int row) {
    if (row < 0 || row >= m_rows.size()) return;
    m_picked = {m_rows[row].path};
    m_current = m_anchor = row;
    selected();
}

void Folder::toggle(int row) {
    if (row < 0 || row >= m_rows.size()) return;
    const QString p = m_rows[row].path;
    if (!m_picked.remove(p)) m_picked.insert(p);
    m_current = m_anchor = row;
    selected();
}

void Folder::range(int row) {
    if (row < 0 || row >= m_rows.size()) return;
    if (m_anchor < 0) m_anchor = 0;
    m_picked.clear();
    for (int i = std::min(row, m_anchor); i <= std::max(row, m_anchor); ++i) m_picked.insert(m_rows[i].path);
    m_current = row;
    selected();
}

void Folder::bandStart(bool keep) { m_base = keep ? m_picked : QSet<QString>(); }

void Folder::band(int firstLine, int lastLine, int firstColumn, int lastColumn, int columns) {
    QSet<QString> now = m_base;
    int last = -1;
    for (int line = std::max(0, firstLine); line <= lastLine; ++line) {
        if (qint64(line) * columns >= m_rows.size()) break;
        for (int c = std::max(0, firstColumn); c <= std::min(lastColumn, columns - 1); ++c)
            if (const int i = line * columns + c; i < m_rows.size()) { now.insert(m_rows[i].path); last = i; }
    }
    if (now == m_picked) return;
    m_picked = now;
    if (last >= 0) m_current = m_anchor = last;
    selected();
}

void Folder::all() {
    for (const Entry &e : std::as_const(m_rows)) m_picked.insert(e.path);
    selected();
}

void Folder::none() {
    m_picked.clear();
    selected();
}

QStringList Folder::selection() const {
    QStringList out;
    if (m_picked.isEmpty()) return out;
    for (const Entry &e : m_rows) if (m_picked.contains(e.path)) out << e.path;
    return out;
}

QStringList Folder::byDate() const {
    QList<Entry> l;
    for (const Entry &e : m_rows) if (m_picked.contains(e.path)) l << e;
    std::stable_sort(l.begin(), l.end(), [](const Entry &a, const Entry &b) { return a.modified < b.modified; });
    QStringList out;
    for (const Entry &e : std::as_const(l)) out << e.path;
    return out;
}

QString Folder::summary() const {
    const auto things = [&](qsizetype n) { return QString::number(n) + (!results() ? (n == 1 ? " item" : " items") : " found"); };
    QString s = things(m_rows.size());
    if (results() && m_found.size() >= kMostFound) s = "The first " + s;
    if (m_searching) s += ", still looking";
    if (m_measuring && !results()) {
        qint64 sum = 0, left = 0;
        for (const Entry &e : m_all) { if (e.dir && e.room < 0 && !e.link) ++left; sum += e.dir ? std::max<qint64>(0, e.room) : e.size; }
        s += "  ·  " + sizeText(sum) + " in all" + (left ? ", still adding up " + QString::number(left) + (left == 1 ? " folder" : " folders") : QString());
    }
    if (m_picked.isEmpty()) return s;
    qint64 bytes = 0;
    bool file = false;
    for (const Entry &e : m_rows) if (m_picked.contains(e.path) && !e.dir) { bytes += e.size; file = true; }
    return s + "  ·  " + QString::number(m_picked.size()) + " selected" + (file ? " (" + sizeText(bytes) + ")" : QString());
}

int Folder::typed(const QString &letters) const {
    const QString q = fold(letters);
    const int n = int(m_rows.size()), from = q.size() > 1 ? std::max(m_current, 0) : m_current + 1;          // one letter again: the next with it
    for (int i = 0; i < n; ++i)
        if (fold(m_rows[(from + i) % n].name).startsWith(q)) return (from + i) % n;
    return -1;
}

}  // namespace files
