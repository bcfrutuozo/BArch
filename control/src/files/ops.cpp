#include "ops.h"
#include "archive.h"
#include "core.h"

#include <QBuffer>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QProcess>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QUrl>

namespace fs = std::filesystem;
namespace disk = engine::disk;
using engine::Choice;
using engine::Phase;

namespace files {

static fs::path native(const QString &p) { return fs::path(QDir::toNativeSeparators(p).toStdU16String()); }
static QString qt(const fs::path &p) { return QDir::fromNativeSeparators(QString::fromStdString(disk::utf8(p))); }
static QString text(const engine::Error &e) { return QString::fromStdString(disk::explain(e)); }
static QString nameOf(const QString &path) { return QFileInfo(path).fileName(); }
static QString things(qsizetype n) { return n == 1 ? QString("1 item") : QString::number(n) + " items"; }
static QString called(const QStringList &paths) { return paths.size() == 1 ? "“" + nameOf(paths.first()) + "”" : things(paths.size()); }
static fs::path journal() { return native(QDir::homePath() + "/.local/state/barch/files/jobs"); }
static QVariantList list(const std::vector<engine::Fail> &fails) {
    QVariantList l;
    for (const engine::Fail &f : fails) { if (l.size() >= 500) break; l.append(QVariantMap{{"path", qt(f.path)}, {"why", QString::fromStdString(f.why)}}); }
    return l;
}
static QStringList folders(const QStringList &paths) {
    QStringList l;
    for (const QString &p : paths) if (const QString d = QFileInfo(p).path(); !l.contains(d)) l << d;
    return l;
}

Ops::Ops(QObject *parent) : QObject(parent) {
    m_tick.setInterval(200);
    connect(&m_tick, &QTimer::timeout, this, &Ops::show);
    if (auto *c = QGuiApplication::clipboard()) connect(c, &QClipboard::dataChanged, this, &Ops::readClip);
    QTimer::singleShot(0, this, &Ops::readClip);
    look();
}
Ops::~Ops() {
    m_alive->stopped = true;
    for (Task &t : m_tasks) t.op->control.cancel();
    for (Outside &o : m_outside) { o.p->disconnect(this); o.p->kill(); }
}

void Ops::off(std::function<std::function<void()>()> work) {
    pool()->start([job = m_alive, work = std::move(work)] {
        if (auto done = work()) Job::deliver(job, std::move(done));
    });
}

void Ops::did(const QString &text, std::function<void()> back) {
    m_undo.append({text, std::move(back)});
    if (m_undo.size() > 20) m_undo.removeFirst();
    emit undoChanged();
}

// ---- the clipboard, the way the other file managers read and write it
void Ops::clip(const QStringList &paths, bool cut) {
    if (paths.isEmpty()) return;
    auto *m = new QMimeData;
    QList<QUrl> urls;
    QByteArray gnome = cut ? "cut" : "copy";
    for (const QString &p : paths) {
        urls << QUrl::fromLocalFile(p);
        gnome += '\n' + urls.constLast().toEncoded();
    }
    m->setUrls(urls);
    m->setText(paths.join('\n'));
    m->setData("x-special/gnome-copied-files", gnome);
    m->setData("application/x-kde-cutselection", cut ? "1" : "0");
#ifdef Q_OS_WIN
    m->setData("application/x-qt-windows-mime;value=\"Preferred DropEffect\"", QByteArray::fromRawData(cut ? "\2\0\0\0" : "\5\0\0\0", 4));
#endif
    QGuiApplication::clipboard()->setMimeData(m);
    readClip();
}

static bool isCut(const QMimeData *m) {
#ifdef Q_OS_WIN
    const QByteArray d = m->data("application/x-qt-windows-mime;value=\"Preferred DropEffect\"");
    if (!d.isEmpty()) return d[0] & 2;
#endif
    return m->data("x-special/gnome-copied-files").startsWith("cut") || m->data("application/x-kde-cutselection").startsWith('1');
}
static QStringList localFiles(const QMimeData *m) {
    QStringList l;
    for (const QUrl &u : m->urls()) if (u.isLocalFile()) l << QDir::cleanPath(u.toLocalFile());
    return l;
}

static const char *const Inside = "application/x-barch-inside";          // the archive, then what is wanted of it, a line each
void Ops::clipInside(const QString &archive, const QStringList &what) {
    if (what.isEmpty()) return;
    auto *m = new QMimeData;
    m->setData(Inside, (archive + '\n' + what.join('\n')).toUtf8());
    m->setText(what.join('\n'));
    QGuiApplication::clipboard()->setMimeData(m);
    readClip();
}

void Ops::readClip() {
    const QMimeData *m = QGuiApplication::clipboard() ? QGuiApplication::clipboard()->mimeData() : nullptr;
    const QStringList files = m ? localFiles(m) : QStringList();
    m_canPaste = !files.isEmpty() || (m && (m->hasImage() || m->hasFormat(Inside)));
    m_cut = m && isCut(m) ? files : QStringList();
    emit clipChanged();
}

void Ops::paste(const QString &dir) {
    const QMimeData *m = QGuiApplication::clipboard()->mimeData();
    if (!m) return;
    if (m->hasFormat(Inside)) {
        const QStringList l = QString::fromUtf8(m->data(Inside)).split('\n');
        extract(l.first(), l.mid(1), dir);
        return;
    }
    const QStringList files = localFiles(m);
    if (!files.isEmpty()) {
        if (!isCut(m)) { copy(files, dir); return; }
        move(files, dir);
        QGuiApplication::clipboard()->clear();          // moved once: a second paste would find nothing
        return;
    }
    if (!m->hasImage()) { emit say("Nothing to paste", false); return; }
    const QImage image = qvariant_cast<QImage>(m->imageData());
    off([this, image, dir]() -> std::function<void()> {
        const fs::path in = native(dir);
        engine::Error e;
        fs::path name = "Pasted picture.png";
        if (disk::look(in / name, e).kind != engine::Kind::None) name = engine::freeName(in, name, false, false);
        const QString path = qt(in / name);
        QFile f(path);
        const bool ok = f.open(QIODevice::WriteOnly | QIODevice::NewOnly) && image.save(&f, "PNG") && f.flush();
        if (!ok && f.isOpen()) f.remove();
        return [this, ok, path, dir] {
            if (!ok) { emit say("The picture could not be written here", true); return; }
            emit touched({dir});
            emit made({path}, dir);
            did("the picture pasted", [this, path] { trash({path}, false); });
        };
    });
}

QStringList Ops::dropped(const QString &uris) const {
    QStringList l;
    for (const QString &line : uris.split('\n', Qt::SkipEmptyParts)) {
        const QUrl u(line.trimmed(), QUrl::StrictMode);
        if (!line.startsWith('#') && u.isLocalFile()) l << QDir::cleanPath(u.toLocalFile());
    }
    return l;
}

bool Ops::sameDisk(const QString &path, const QString &dir) const {
#ifdef Q_OS_WIN
    return path.left(2).compare(dir.left(2), Qt::CaseInsensitive) == 0;
#else
    QFile info("/proc/self/mountinfo");
    if (!info.open(QIODevice::ReadOnly)) return false;
    const QList<Mount> mounts = parseMounts(QString::fromUtf8(info.readAll()));
    const auto of = [&](const QString &p) {
        QString best;
        for (const Mount &m : mounts) if (m.target.size() >= best.size() && (p == m.target || m.target == "/" || p.startsWith(m.target + '/'))) best = m.target;
        return best;
    };
    return of(QFileInfo(path).path()) == of(dir);
#endif
}

// ---- copies and moves
static std::vector<engine::Pair> pairsTo(const QStringList &paths, const QString &dir) {
    std::vector<engine::Pair> pairs;
    for (const QString &p : paths) if (!nameOf(p).isEmpty()) pairs.push_back({native(p), native(dir) / native(nameOf(p))});
    return pairs;
}
void Ops::copy(const QStringList &paths, const QString &dir) { add(false, pairsTo(paths, dir), "Copying " + called(paths) + " to " + nameOf(dir), dir); }
void Ops::move(const QStringList &paths, const QString &dir) { add(true, pairsTo(paths, dir), "Moving " + called(paths) + " to " + nameOf(dir), dir); }

void Ops::add(bool move, const std::vector<engine::Pair> &pairs, const QString &title, const QString &dir, bool undoing, bool resume) {
    if (pairs.empty()) return;
    Task t;
    t.id = ++m_last;
    t.op = std::make_shared<engine::Operation>(move, pairs);
    t.op->journal = journal();
    t.op->resume = resume;
    t.op->makeParents = undoing;
    t.title = title;
    t.dir = dir;
    t.undoing = undoing;
    for (const engine::Pair &p : pairs) t.sources << qt(p.from);
    m_tasks.push_back(std::move(t));
    m_tick.start();
    plan(m_tasks.back());
}

Ops::Task *Ops::find(int id) {
    for (Task &t : m_tasks) if (t.id == id) return &t;
    return nullptr;
}

void Ops::plan(Task &t) {
    t.state = Task::Planning;
    t.since.start();
    off([this, op = t.op, id = t.id, from = native(t.sources.first()), to = native(t.dir)]() -> std::function<void()> {
        const bool ok = op->plan();
        // a stick or a turning disk does one thing at a time: two copies there make both slower
        std::vector<uint64_t> lanes;
        for (const fs::path &p : {from, to}) { engine::Error e; if (ok && disk::lanes(p).max == 1) lanes.push_back(disk::look(p, e).device); }
        return [this, op, id, ok, lanes] {
            Task *t = find(id);
            if (!t) return;
            if (!ok) {
                const bool canceled = op->control.cancelled();
                const QString why = QString::fromStdString(op->refused);
                m_tasks.remove_if([id](const Task &x) { return x.id == id; });
                show();
                if (!canceled) emit say(why, true);
                next();
                return;
            }
            t->lanes = lanes;
            // continuing or taking back: what is taken is left alone, and told
            if (t->undoing) for (engine::Conflict &c : op->conflicts) c.choice = Choice::Skip;
            t->at = 0;
            t->state = !t->undoing && !op->conflicts.empty() ? Task::Asking : Task::Waiting;
            if (t->state == Task::Asking) ask();
            next();
        };
    });
}

// the next that can go: one that shares a slow disk with another waits for it
void Ops::next() {
    for (Task &t : m_tasks) {
        if (t.state != Task::Waiting) continue;
        bool taken = false;
        for (const Task &o : m_tasks) if (o.state == Task::Running) for (const uint64_t d : t.lanes) taken = taken || std::find(o.lanes.begin(), o.lanes.end(), d) != o.lanes.end();
        if (!taken) run(t);
    }
    show();
}

void Ops::run(Task &t) {
    t.state = Task::Running;
    t.since.start();
    // its own thread: a long copy must not hold one of the pool's
    std::thread([op = t.op, job = m_alive, this, id = t.id] {
        op->run();
        Job::deliver(job, [this, id] { ended(id); });
    }).detach();
}

void Ops::ended(int id) {
    Task *found = find(id);
    if (!found) return;
    const Task t = *found;
    m_tasks.remove_if([id](const Task &x) { return x.id == id; });
    const engine::Operation &op = *t.op;
    const bool canceled = op.control.cancelled(), bad = !op.fails.empty() || !op.stopped.empty();
    const QString verb = op.isMove() ? "moved" : "copied";
    QStringList paths, dirs = folders(t.sources) << t.dir;
    for (const engine::Pair &p : op.tops()) { const QString to = qt(p.to); if (QFileInfo(to).path() == t.dir) paths << to; }
    // everything that went, for its place back; what replaced something stays, since what was there is gone
    if (!t.undoing && !op.isMove() && !op.made.empty())
        did("the copy of " + called(t.sources), [this, made = op.made, dirs] {
            off([this, made, dirs]() -> std::function<void()> {
                engine::Control c;
                size_t n = 0;
                const auto fails = engine::undoCopy(made, c, n);
                return [this, fails, dirs] {
                    emit touched(dirs);
                    if (fails.empty()) emit say("The copies were removed", false); else emit report("Some copies stay", list(fails));
                };
            });
        });
    if (!t.undoing && op.isMove() && !op.moved.empty()) {
        std::vector<engine::Pair> back;
        for (const engine::Pair &p : op.moved) back.push_back({p.to, p.from});
        did("the move of " + called(t.sources), [this, back, dir = QFileInfo(t.sources.first()).path(), n = called(t.sources)] { add(true, back, "Moving " + n + " back", dir, true); });
    }
    emit touched(dirs);
    if (!canceled && !t.undoing) emit made(paths, t.dir);
    QString said;
    const QString count = QString::number(op.done) + (op.done == 1 ? " file " : " files ");
    if (canceled) said = "Canceled. " + (op.done ? count + (op.done == 1 ? "was already " : "were already ") + verb + (op.made.empty() && op.moved.empty() ? QString() : QString(" (Ctrl+Z takes them back)")) : QString("Nothing was ") + verb);
    else if (!op.stopped.empty()) said = "Stopped: " + QString::fromStdString(op.stopped) + ". " + count + (op.done == 1 ? "was " : "were ") + verb;
    else if (bad) said = QString::number(op.fails.size()) + " could not be " + verb;
    else if (t.undoing) said = "Everything is back in its place";
    else if (op.done == 0 && op.skipped) said = "Nothing was " + verb;
    else said = (op.skipped ? things(qsizetype(op.done)) : called(t.sources)) + " " + verb + (op.skipped ? ", " + QString::number(op.skipped) + " skipped" : QString()) + (op.replaced ? ", " + QString::number(op.replaced) + " replaced" : QString());
    emit say(said, bad);
    if (bad && !canceled) emit report(said, list(op.fails));
    if (!canceled) emit finished(said, bad, int(t.since.elapsed() / 1000));
    next();
    ask();
}

void Ops::pause(int id) { if (Task *t = find(id)) { t->op->control.pause(!t->op->control.paused()); show(); } }
void Ops::cancel(int id) {
    for (Outside &o : m_outside) if (o.id == id) { o.leaving = true; o.p->kill(); show(); return; }
    Task *t = find(id);
    if (!t) return;
    t->op->control.cancel();
    if (t->state != Task::Asking && t->state != Task::Waiting) return;          // the others end by themselves
    m_tasks.remove_if([id](const Task &x) { return x.id == id; });
    ask();
    next();
}

// ---- a name that is taken
void Ops::ask() {
    QVariantMap q;
    for (const Task &t : m_tasks) {
        if (t.state != Task::Asking) continue;
        const engine::Conflict &c = t.op->conflicts[t.at];
        const auto side = [](const fs::path &p, const engine::Info &i) {
            const QDateTime when = QDateTime::fromMSecsSinceEpoch(i.mtime / 1000000);
            return QVariantMap{{"path", qt(p)}, {"dir", i.kind == engine::Kind::Dir}, {"size", i.kind == engine::Kind::Dir ? QString("folder") : sizeText(qint64(i.size))},
                               {"when", whenText(when, QDateTime::currentDateTime())}, {"stamp", when.toSecsSinceEpoch()}};
        };
        size_t left = 0;
        for (size_t i = t.at + 1; i < t.op->conflicts.size(); ++i) if (t.op->conflicts[i].choice == Choice::Ask) ++left;
        q = {{"id", t.id}, {"name", qt(c.to.filename())}, {"folder", qt(c.to.parent_path())}, {"from", side(c.from, c.source)}, {"there", side(c.to, c.there)}, {"left", qulonglong(left)},
             {"replaceable", c.replaceable}, {"newer", c.source.mtime > c.there.mtime}, {"same", c.source.size == c.there.size && c.source.mtime / 2000000000 == c.there.mtime / 2000000000}, {"move", t.op->isMove()}};
        break;
    }
    if (q == m_question) return;
    m_question = q;
    emit questionChanged();
}

void Ops::answer(const QString &choice, bool all) {
    Task *t = find(m_question.value("id").toInt());
    if (!t || t->state != Task::Asking) return;
    if (choice == "stop") { cancel(t->id); return; }
    const Choice pick = choice == "replace" ? Choice::Replace : choice == "newer" ? Choice::Newer : choice == "both" ? Choice::Both : Choice::Skip;
    auto &list = t->op->conflicts;
    list[t->at].choice = pick;
    if (all) for (engine::Conflict &c : list) if (c.choice == Choice::Ask) c.choice = pick;
    while (t->at < list.size() && list[t->at].choice != Choice::Ask) ++t->at;
    if (t->at >= list.size()) t->state = Task::Waiting;
    ask();
    next();
}

static QString duration(double s) {
    if (s < 0) return {};
    if (s < 5) return "a moment left";
    if (s < 60) return QString::number(int(s / 5 + 1) * 5) + " s left";
    if (s < 3600) return QString::number(int(s / 60 + 0.5)) + " min left";
    return QString::number(int(s / 3600)) + " h " + QString::number(int(s / 60) % 60) + " min left";
}

void Ops::show() {
    QVariantList l;
    for (const Task &t : m_tasks) {
        const engine::Progress p = t.op->progress();
        const bool paused = t.op->control.paused(), leaving = t.op->control.cancelled();
        QVariantMap m{{"id", t.id}, {"title", t.title}, {"part", -1.0}, {"now", qt(p.current)}, {"paused", paused}, {"left", QString()}, {"right", QString()}, {"slow", t.since.elapsed() > 350},
                      {"canPause", t.state == Task::Running && p.phase == Phase::Working && !leaving}, {"canCancel", !leaving && p.phase != Phase::Removing && p.phase != Phase::Flushing}};
        if (leaving) m["left"] = "Stopping…";
        else if (t.state == Task::Planning) m["left"] = "Looking at " + QString::number(p.files) + (p.files == 1 ? " file" : " files");
        else if (t.state == Task::Asking) m["left"] = "Waiting for your answer";
        else if (t.state == Task::Waiting) m["left"] = "Waiting for the disk";
        else if (p.phase == Phase::Flushing) { m["left"] = "Making sure everything is on the disk"; m["part"] = 1.0; }
        else if (p.phase == Phase::Removing) { m["left"] = "Taking the originals away"; m["part"] = 1.0; }
        else {
            m["part"] = p.totalBytes ? double(p.bytes) / double(p.totalBytes) : p.totalFiles ? double(p.files) / double(p.totalFiles) : 0;
            m["left"] = (p.totalBytes ? sizeText(qint64(p.bytes)) + " of " + sizeText(qint64(p.totalBytes)) : QString()) + (p.totalFiles > 1 ? QString(p.totalBytes ? "  ·  " : "") + QString::number(p.files) + " of " + QString::number(p.totalFiles) + " files" : QString())
                + (p.lanes > 1 ? "  ·  " + QString::number(p.lanes) + " at a time" : QString());
            m["right"] = paused ? QString("Paused") : p.speed > 0 ? sizeText(qint64(p.speed)) + "/s" + (p.left >= 0 ? "  ·  " + duration(p.left) : QString()) : QString();
        }
        l.append(m);
    }
    for (const Outside &o : m_outside)
        l.append(QVariantMap{{"id", o.id}, {"title", o.title}, {"part", -1.0}, {"now", o.now}, {"paused", false}, {"left", o.leaving ? QString("Stopping…") : o.files ? QString::number(o.files) + (o.files == 1 ? " file" : " files") : QString("Reading…")},
                             {"right", QString()}, {"slow", o.since.elapsed() > 350}, {"canPause", false}, {"canCancel", !o.leaving}});
    if (!busy()) m_tick.stop();
    if (l == m_shown) return;
    m_shown = l;
    emit runningChanged();
}

// ---- names and new things
QString Ops::badName(const QString &name) const {
    if (name.trimmed().isEmpty()) return "It needs a name";
    if (name == "." || name == "..") return "This name is the system's";
    if (name.contains('/')) return "A name cannot have a /";
    if (name.toUtf8().size() > 255) return "The name is too long";
#ifdef Q_OS_WIN
    static const QString bad = "\\:*?\"<>|";
    for (const QChar c : name) if (bad.contains(c) || c < QChar(32)) return QString("A name cannot have ") + bad;
    if (name.endsWith('.') || name.endsWith(' ')) return "Windows does not accept a dot or a space at the end";
#endif
    return {};
}

void Ops::rename(const QString &path, const QString &name, bool keep) {
    const QString dir = QFileInfo(path).path(), to = QDir::cleanPath(dir + '/' + name);
    if (name == nameOf(path)) return;
    if (const QString why = badName(name); !why.isEmpty()) { emit say(why, true); return; }
    off([this, path, to, dir, keep]() -> std::function<void()> {
        const fs::path a = native(path), b = native(to);
        engine::Error e = disk::rename(a, b, false), skip;
        if (e == std::errc::file_exists && path.compare(to, Qt::CaseInsensitive) == 0) {
            // only capitals change, on a disk that does not tell them apart: by way of another name
            const engine::Info x = disk::look(a, skip), y = disk::look(b, skip);
            const fs::path mid = a.parent_path() / engine::freeName(a.parent_path(), a.filename(), true, false);
            if (x.inode && x.inode == y.inode && x.device == y.device && !(e = disk::rename(a, mid, false)) && (e = disk::rename(mid, b, false))) disk::rename(mid, a, false);
        }
        return [this, e, path, to, dir, keep] {
            if (e) { emit say(e == std::errc::file_exists ? "There is already something called “" + nameOf(to) + "” here" : text(e), true); return; }
            emit touched({dir});
            emit made({to}, dir);
            if (keep) did("the new name of “" + nameOf(to) + "”", [this, path, to] { rename(to, nameOf(path), false); });
        };
    });
}

void Ops::makeFolder(const QString &dir, const QString &name) {
    if (const QString why = badName(name); !why.isEmpty()) { emit say(why, true); return; }
    off([this, dir, name]() -> std::function<void()> {
        const QString path = QDir::cleanPath(dir + '/' + name);
        const engine::Error e = disk::makeDir(native(path));
        return [this, e, dir, path] {
            if (e) { emit say(e == std::errc::file_exists ? "There is already something called “" + nameOf(path) + "” here" : text(e), true); return; }
            emit touched({dir});
            emit made({path}, dir);
            did("the folder “" + nameOf(path) + "”", [this, path, dir] {
                off([this, path, dir]() -> std::function<void()> {
                    const engine::Error e = disk::removeDir(native(path));
                    return [this, e, dir] { emit touched({dir}); emit say(e ? "The folder stays: " + text(e) : QString("The folder was removed"), bool(e)); };
                });
            });
        };
    });
}

void Ops::makeFile(const QString &dir, const QString &name) {
    if (const QString why = badName(name); !why.isEmpty()) { emit say(why, true); return; }
    off([this, dir, name]() -> std::function<void()> {
        const QString path = QDir::cleanPath(dir + '/' + name);
        QFile f(path);
        const bool there = QFileInfo::exists(path), ok = !there && f.open(QIODevice::WriteOnly | QIODevice::NewOnly);
        return [this, ok, there, dir, path, why = f.errorString()] {
            if (!ok) { emit say(there ? "There is already something called “" + nameOf(path) + "” here" : why, true); return; }
            emit touched({dir});
            emit made({path}, dir);
            did("the file “" + nameOf(path) + "”", [this, path] { trash({path}, false); });          // it may have been written to since
        };
    });
}

// ---- the trash
void Ops::trash(const QStringList &paths, bool keep) {
    if (paths.isEmpty()) return;
    off([this, paths, keep]() -> std::function<void()> {
        const Throwing t = toTrash(paths);
        return [this, t, paths, keep] {
            emit touched(folders(paths));
            if (!t.done.isEmpty()) {
                QStringList from;
                for (const Thrown &x : t.done) from << x.from;
                emit say(called(from) + " to the trash", false);
#ifndef Q_OS_WIN
                if (keep) did(called(from) + " thrown away", [this, done = t.done, from] {
                    off([this, done, from]() -> std::function<void()> {
                        Restoring all;
                        for (const Thrown &x : done) { const Restoring r = files::restore(x.trash, {x.name}); all.back += r.back; all.failed += r.failed; }
                        return [this, all, from] {
                            emit touched(folders(from));
                            if (!all.back.isEmpty()) { emit made(all.back, QFileInfo(all.back.first()).path()); emit say(called(all.back) + " back from the trash", false); }
                            if (!all.failed.isEmpty()) emit say(all.failed.first().first + ": " + all.failed.first().second, true);
                        };
                    });
                });
#endif
            }
            if (!t.failed.isEmpty()) {
                QVariantList l;
                for (const auto &f : t.failed) l.append(QVariantMap{{"path", f.first}, {"why", f.second}});
                emit say(nameOf(t.failed.first().first) + ": " + t.failed.first().second, true);
                if (l.size() > 1) emit report(things(l.size()) + " could not go to the trash", l);
            }
            if (!t.homeless.isEmpty()) emit wantErase(t.homeless);
        };
    });
}

void Ops::restore(const QStringList &paths) {
    off([this, paths]() -> std::function<void()> {
        Restoring all;
        for (const QString &p : paths) {          // .../Trash/files/name
            const Restoring r = files::restore(QFileInfo(QFileInfo(p).path()).path(), {nameOf(p)});
            all.back += r.back;
            all.failed += r.failed;
        }
        return [this, all, paths] {
            emit touched(folders(paths) + folders(all.back));
            if (!all.back.isEmpty()) {
                emit say(called(all.back) + " back in " + (all.back.size() == 1 ? QFileInfo(all.back.first()).path() : QString("their places")), false);
                did("putting " + called(all.back) + " back", [this, back = all.back] { trash(back, false); });
            }
            if (!all.failed.isEmpty()) emit say(all.failed.first().first + ": " + all.failed.first().second, true);
        };
    });
}

void Ops::erase(const QStringList &paths) {
    emit say("Deleting " + called(paths) + "…", false);
    off([this, paths]() -> std::function<void()> {
        engine::Control c;
        const Purged p = files::erase(paths, c);
        return [this, p, paths] {
            emit touched(folders(paths));
            if (p.failed.isEmpty()) emit say(called(paths) + " deleted for good", false);
            else emit say(QString::number(p.failed.size()) + " could not be deleted (" + nameOf(p.failed.first()) + "): " + p.error, true);
        };
    });
}

void Ops::undo() {
    if (m_undo.isEmpty()) { emit say("Nothing to undo", false); return; }
    const Undo u = m_undo.takeLast();
    emit undoChanged();
    emit say("Undoing " + u.text, false);
    u.back();
}

// ---- archives
void Ops::outside(const QString &title, const QString &program, const QStringList &args, const QString &in, const QByteArray &input, std::function<void(bool, bool, int, const QString &)> done) {
    auto *p = new QProcess(this);
    quiet(*p);
    p->setWorkingDirectory(in);
    const int id = ++m_last;
    m_outside.push_back({id, title, {}, p, 0, false, {}, {}});
    m_outside.back().since.start();
    m_tick.start();
    const auto of = [this, id]() -> Outside * { for (Outside &o : m_outside) if (o.id == id) return &o; return nullptr; };
    const auto heard = [of](const QByteArray &text) {          // "x name" a line
        Outside *o = of();
        if (!o) return;
        if (o->p->property("locked").toBool()) return;
        o->said += text;
        if (o->said.contains("Enter passphrase")) {          // bsdtar asks nobody, over and over
            o->p->setProperty("locked", true);
            o->p->setProperty("error", "Enter passphrase");
            o->p->kill();
            return;
        }
        qsizetype at;
        while ((at = o->said.indexOf('\n')) >= 0) {
            const QByteArray line = o->said.first(at);
            if (line.startsWith("x ") || line.startsWith("a ")) { ++o->files; o->now = QString::fromUtf8(line.mid(2)); }
            else if (!line.trimmed().isEmpty() && !(line.contains("Error exit delayed") && !o->p->property("error").toString().isEmpty())) o->p->setProperty("error", QString::fromUtf8(line));
            o->said.remove(0, at + 1);
        }
    };
    const auto end = [this, of, id, done](bool ok) {
        Outside *o = of();
        if (!o) return;
        const bool left = o->leaving;
        const int files = o->files;
        const QString error = o->p->property("error").toString();
        o->p->deleteLater();
        m_outside.remove_if([id](const Outside &x) { return x.id == id; });
        done(ok && !left, left, files, error);
        show();
    };
    connect(p, &QProcess::readyReadStandardError, this, [p, heard] { heard(p->readAllStandardError()); });
    connect(p, &QProcess::readyReadStandardOutput, this, [p, heard] { heard(p->readAllStandardOutput()); });
    connect(p, &QProcess::finished, this, [p, heard, end](int code, QProcess::ExitStatus how) { heard(p->readAllStandardError() + '\n'); end(how == QProcess::NormalExit && code == 0); });
    connect(p, &QProcess::errorOccurred, this, [p, end](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { p->setProperty("error", p->program() + " is not installed"); end(false); } });
    p->start(program, args);
    p->write(input);
    p->closeWriteChannel();
}

// a folder of our own beside where things will go, so that giving them their names is instant
// Each has a note with its place, so that one left by a crash is removed by the next run
static QString notes() { return QDir::homePath() + "/.local/state/barch/files/apart"; }
static QString noteOf(const QString &temp) { return notes() + '/' + QString::number(QCoreApplication::applicationPid()) + nameOf(temp); }
static QString apart(const QString &dir) {
    const QString path = QDir::cleanPath(dir + "/.~barch-x" + QString::number(QRandomGenerator::global()->generate64(), 36));
    QDir().mkpath(notes());
    QFile note(noteOf(path));
    if (!note.open(QIODevice::WriteOnly) || note.write(path.toUtf8()) < 0) return {};
    note.close();
    if (QDir().mkdir(path)) return path;
    note.remove();
    return {};
}
static void sweep(const QString &temp) {          // also when it already has its name and is not there
    if (!nameOf(temp).startsWith(".~barch-x")) return;
    engine::Control c;
    if (erase({temp}, c).failed.isEmpty()) QFile::remove(noteOf(temp));
}
static void sweepOld() {
    for (const QFileInfo &f : QDir(notes()).entryInfoList(QDir::Files)) {
        const QString pid = f.fileName().section('.', 0, 0);
        if (pid == QString::number(QCoreApplication::applicationPid()) || QFileInfo::exists("/proc/" + pid)) continue;
        QFile note(f.filePath());
        if (!note.open(QIODevice::ReadOnly)) continue;
        const QString temp = QString::fromUtf8(note.readAll());
        note.close();
        engine::Control c;
        if (!nameOf(temp).startsWith(".~barch-x") || erase({temp}, c).failed.isEmpty()) note.remove();
    }
}
void Ops::aside(const QString &dir, std::function<void(const QString &)> then) {
    off([this, dir, then]() -> std::function<void()> {
        const QString temp = apart(dir);
        return [this, dir, temp, then] { if (temp.isEmpty()) emit say("Nothing can be written in " + dir, true); else then(temp); };
    });
}
static bool isThere(const fs::path &p) { engine::Error e; return disk::look(p, e).kind != engine::Kind::None; }

void Ops::extract(const QString &archive, const QStringList &what, const QString &dir, const QString &password) {
    aside(dir, [=, this](const QString &temp) {
        QStringList names;
        for (const QString &w : what) names << w.mid(archive.size() + 1);
        const QString inside = names.isEmpty() ? QString() : names.first().contains('/') ? names.first().section('/', 0, -2) : QString();
        QStringList args;
        QByteArray input;
        QString program = tarProgram();
        if (password.isEmpty()) {
            args = {"-xvf", QDir::toNativeSeparators(archive), "-C", QDir::toNativeSeparators(temp), "--"};
            for (const QString &n : std::as_const(names)) args << tarPattern(n);
            if (names.isEmpty()) args.removeLast();
        } else {          // the only one here that knows every kind of password; it reads it, so it is in nobody's list of processes
            program = "7z";
            args = QStringList{"x", "-y", "-bb1", "-bsp0", "-spd", "-o" + temp, "--", archive} + names;
            input = password.toUtf8() + '\n';
        }
        const QString title = names.isEmpty() ? "Extracting “" + nameOf(archive) + "”" : "Extracting " + called(what) + " from " + nameOf(archive);
        outside(title, program, args, temp, input, [this, archive, what, dir, temp, inside, names, password](bool ok, bool canceled, int, const QString &error) {
            if (!ok) {
                off([this, temp, dir]() -> std::function<void()> { sweep(temp); return [this, dir] { emit touched({dir}); }; });
                if (canceled) emit say("Canceled: nothing was extracted", false);
                else if (wantsPassword(error) || !password.isEmpty()) emit wantPassword(archive, what, dir, !password.isEmpty());
                else emit say("It could not be extracted. " + QString(error).remove("bsdtar: "), true);
                return;
            }
            off([this, archive, dir, temp, inside, names]() -> std::function<void()> {
                // everything: as it is if it is one thing, else in a folder with the archive's name. Some of it: just those
                const fs::path from = native(temp + (inside.isEmpty() ? QString() : '/' + inside)), to = native(dir);
                engine::Error e;
                std::vector<fs::path> list;
                for (const fs::path &n : disk::names(from, e)) list.push_back(n);
                QStringList placed;
                const auto place = [&](const fs::path &what, fs::path name) {
                    const bool folder = disk::look(what, e).kind == engine::Kind::Dir;
                    if (isThere(to / name)) name = engine::freeName(to, name, folder, false);
                    e = disk::rename(what, to / name, false);
                    if (e == std::errc::permission_denied && folder && disk::unlock(what, true)) e = disk::rename(what, to / name, false);
                    if (!e) placed << qt(to / name);
                };
                if (names.isEmpty() && list.size() != 1) {
                    if (!list.empty()) { disk::unlock(native(temp), true); place(native(temp), native(archiveStem(nameOf(archive)))); }
                } else for (const fs::path &n : list) place(from / n, n);
                const bool empty = list.empty();
                sweep(temp);
                return [this, e, empty, placed, dir, archive] {
                    emit touched({dir});
                    if (e || empty) { emit say(empty ? QString("There is nothing in it") : text(e), true); return; }
                    emit made(placed, dir);
                    emit say(called(placed) + " extracted", false);
                    did("extracting “" + nameOf(archive) + "”", [this, placed] { trash(placed, false); });
                };
            });
        });
    });
}

bool Ops::isArchive(const QString &name) const { return files::isArchive(name); }

void Ops::openInside(const QString &path) {
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/barch/files/opened";
    QDir().mkpath(cache);          // swept by the next run, once this one is over
    aside(cache, [=, this](const QString &temp) {
        const Within w = within(path);
        if (w.file.isEmpty()) return;
        outside("Opening “" + nameOf(path) + "”", tarProgram(), {"-xf", QDir::toNativeSeparators(w.file), "-C", QDir::toNativeSeparators(temp), "--", tarPattern(w.inside)}, temp, {}, [this, temp, w](bool ok, bool canceled, int, const QString &error) {
            const QString file = temp + '/' + w.inside;
            if (ok) { QFile::setPermissions(file, QFile::ReadOwner); emit opened(file); }          // what would be written to it would be lost
            else if (!canceled) emit say(wantsPassword(error) ? QString("It has a password: extract it first") : "It could not be opened. " + error, true);
        });
    });
}

void Ops::compress(const QStringList &paths, const QString &name) {
    if (paths.isEmpty()) return;
    if (const QString why = badName(name); !why.isEmpty()) { emit say(why, true); return; }
    const QString dir = QFileInfo(paths.first()).path();
    aside(dir, [=, this](const QString &temp) {
        const QString file = temp + '/' + name;
        // ./name, and the ./ taken off inside: a name may begin with - or @, which mean something to it
        QStringList args{"-acvf", QDir::toNativeSeparators(file)};
    #ifndef Q_OS_WIN
        if (name.endsWith(".zst")) args << "--options" << "zstd:threads=0";
        args << "-s" << ",^\\./,,";
    #endif
        args << "-C" << QDir::toNativeSeparators(dir);
        for (const QString &p : paths) args << "./" + nameOf(p);
        outside("Compressing " + called(paths) + " to " + name, tarProgram(), args, dir, {}, [this, file, name, dir, temp](bool ok, bool canceled, int, const QString &error) {
            off([this, ok, canceled, error, file, name, dir, temp]() -> std::function<void()> {
                engine::Error e;
                fs::path to = native(name);
                if (ok) {
                    if (isThere(native(dir) / to)) to = engine::freeName(native(dir), to, false, false);
                    e = disk::rename(native(file), native(dir) / to, false);
                }
                sweep(temp);
                const QString at = qt(native(dir) / to);
                return [this, ok, canceled, e, error, at, dir] {
                    emit touched({dir});
                    if (canceled) { emit say("Canceled: nothing was compressed", false); return; }
                    if (!ok || e) { emit say("It could not be compressed. " + (e ? text(e) : QString(error).remove("bsdtar: ")), true); return; }
                    emit made({at}, dir);
                    emit say("“" + nameOf(at) + "” is ready", false);
                    did("compressing to “" + nameOf(at) + "”", [this, at] { trash({at}, false); });
                };
            });
        });
    });
}

// ---- what a crash or a power cut left half way
void Ops::look() {
    off([this]() -> std::function<void()> {
        sweepOld();
        auto cuts = engine::cutShort(journal());
        if (cuts.empty()) return {};
        return [this, cuts] { m_cuts = cuts; emit interruptedChanged(); };
    });
}
QVariantList Ops::interrupted() const {
    QVariantList l;
    for (size_t i = 0; i < m_cuts.size(); ++i) {
        QStringList names;
        for (const engine::Pair &p : m_cuts[i].pairs) names << qt(p.from);
        l.append(QVariantMap{{"n", int(i)}, {"text", QString(m_cuts[i].move ? "Moving " : "Copying ") + called(names) + " to " + nameOf(qt(m_cuts[i].pairs.front().to.parent_path())) + " was cut short"}});
    }
    return l;
}
void Ops::goOn(int n) {
    if (n < 0 || size_t(n) >= m_cuts.size()) return;
    const engine::Cut cut = m_cuts[size_t(n)];
    m_cuts.erase(m_cuts.begin() + n);
    emit interruptedChanged();
    off([this, cut]() -> std::function<void()> {
        engine::forget(cut);
        return [this, cut] {
            QStringList names;
            for (const engine::Pair &p : cut.pairs) names << qt(p.from);
            const QString dir = qt(cut.pairs.front().to.parent_path());
            add(cut.move, cut.pairs, QString(cut.move ? "Moving " : "Copying ") + called(names) + " to " + nameOf(dir), dir, false, true);
        };
    });
}
void Ops::giveUp(int n) {
    if (n < 0 || size_t(n) >= m_cuts.size()) return;
    const engine::Cut cut = m_cuts[size_t(n)];
    m_cuts.erase(m_cuts.begin() + n);
    emit interruptedChanged();
    off([cut]() -> std::function<void()> { engine::forget(cut); return {}; });
}

}  // namespace files
