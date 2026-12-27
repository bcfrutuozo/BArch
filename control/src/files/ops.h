// What the window does to files, over the engine (engine/operation.h) and the trash: copies and moves in the background with their
// progress and their questions, the clipboard, names, folders, and taking the last thing back (Ctrl+Z). Everything here is
// called in the window's thread and none of it touches a disk there.
#pragma once
#include "background.h"
#include "engine/operation.h"
#include "trash.h"

#include <QElapsedTimer>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <list>

class QProcess;

namespace files {

class Ops : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // [{ id, title, now, state, part 0..1 or -1, left, right, paused, canPause, canCancel }]
    Q_PROPERTY(QVariantList running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY runningChanged)
    Q_PROPERTY(QVariantMap question READ question NOTIFY questionChanged)          // a name that is taken: empty when there is none
    Q_PROPERTY(QString undoText READ undoText NOTIFY undoChanged)                  // empty: nothing to take back
    Q_PROPERTY(QStringList cut READ cut NOTIFY clipChanged)                        // waiting to be moved by a paste
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY clipChanged)
    Q_PROPERTY(QVariantList interrupted READ interrupted NOTIFY interruptedChanged)          // [{ n, text }] of a run that was cut

public:
    explicit Ops(QObject *parent = nullptr);
    ~Ops() override;

    QVariantList running() const { return m_shown; }
    bool busy() const { return !m_tasks.empty() || !m_outside.empty(); }
    QVariantMap question() const { return m_question; }
    QString undoText() const { return m_undo.isEmpty() ? QString() : m_undo.constLast().text; }
    QStringList cut() const { return m_cut; }
    bool canPaste() const { return m_canPaste; }
    QVariantList interrupted() const;

    Q_INVOKABLE void clip(const QStringList &paths, bool cut);
    Q_INVOKABLE void paste(const QString &dir);          // files, or a picture as a file
    Q_INVOKABLE void copy(const QStringList &paths, const QString &dir);
    Q_INVOKABLE void move(const QStringList &paths, const QString &dir);
    Q_INVOKABLE QStringList dropped(const QString &uris) const;          // the files of a text/uri-list
    Q_INVOKABLE bool sameDisk(const QString &path, const QString &dir) const;          // by what is mounted, without asking the disk

    Q_INVOKABLE QString badName(const QString &name) const;          // why it cannot be a name; empty: it can
    Q_INVOKABLE void rename(const QString &path, const QString &name) { rename(path, name, true); }
    Q_INVOKABLE void makeFolder(const QString &dir, const QString &name);
    Q_INVOKABLE void makeFile(const QString &dir, const QString &name);

    Q_INVOKABLE void trash(const QStringList &paths) { trash(paths, true); }
    Q_INVOKABLE void restore(const QStringList &paths);          // inside a trash
    Q_INVOKABLE void erase(const QStringList &paths);            // for good: the window asked already
    Q_INVOKABLE void undo();

    // archives. `what`: paths inside of it, all of the same folder, as the pane shows them (/x/a.zip/dir/b); none: everything
    Q_INVOKABLE void extract(const QString &archive, const QStringList &what, const QString &dir, const QString &password = {});
    Q_INVOKABLE bool isArchive(const QString &name) const;
    Q_INVOKABLE void openInside(const QString &path);          // a copy of it, apart; answered by opened()
    Q_INVOKABLE void compress(const QStringList &paths, const QString &name);          // the name says the kind: .zip .7z .tar.zst
    Q_INVOKABLE void clipInside(const QString &archive, const QStringList &what);          // for a paste of ours

    Q_INVOKABLE void pause(int id);
    Q_INVOKABLE void cancel(int id);
    Q_INVOKABLE void answer(const QString &choice, bool all);          // skip, replace, newer, both; stop: none of it
    Q_INVOKABLE void goOn(int n);          // of `interrupted`
    Q_INVOKABLE void giveUp(int n);

    // for the other parts that write (extracting an archive): what they made can be taken back
    void did(const QString &text, std::function<void()> back);

signals:
    void runningChanged();
    void questionChanged();
    void undoChanged();
    void clipChanged();
    void interruptedChanged();
    void say(const QString &text, bool bad);
    void made(const QStringList &paths, const QString &dir);          // to select them there
    void touched(const QStringList &dirs);          // what is in them changed: shares do not tell
    void wantErase(const QStringList &paths);          // no trash for them
    void report(const QString &title, const QVariantList &fails);          // [{ path, why }]
    void opened(const QString &file);
    void wantPassword(const QString &archive, const QStringList &what, const QString &dir, bool again);
    void finished(const QString &text, bool bad, int seconds);          // of a long one

private:
    struct Task {
        int id;
        std::shared_ptr<engine::Operation> op;
        QString title, dir;
        enum State { Waiting, Planning, Asking, Running } state = Waiting;
        size_t at = 0;                // the question it is in
        bool undoing = false;
        QStringList sources;
        QElapsedTimer since;
        std::vector<uint64_t> lanes;          // the disks that take one thing at a time
    };
    struct Outside {          // a program at work: bsdtar, 7z
        int id;
        QString title, now;
        QProcess *p;
        int files = 0;
        bool leaving = false;
        QByteArray said;
        QElapsedTimer since;
    };
    struct Undo { QString text; std::function<void()> back; };

    void add(bool move, const std::vector<engine::Pair> &pairs, const QString &title, const QString &dir, bool undoing = false, bool resume = false);
    void next();
    void plan(Task &t);
    void rename(const QString &path, const QString &name, bool keep);          // keep: it can be taken back; no, when it is the taking back
    void trash(const QStringList &paths, bool keep);
    void run(Task &t);
    void ended(int id);
    void ask();
    void show();
    // runs it and tells how it went: how many names it said, and the last of its errors; canceled: neither
    void outside(const QString &title, const QString &program, const QStringList &args, const QString &in, const QByteArray &input, std::function<void(bool ok, bool canceled, int files, const QString &error)> done);
    Task *find(int id);
    void readClip();
    void look();          // for operations that were cut
    void off(std::function<std::function<void()>()> work);          // in the pool; what it returns runs here

    void aside(const QString &dir, std::function<void(const QString &temp)> then);          // a folder of its own in `dir`, to work in
    std::list<Task> m_tasks;
    std::list<Outside> m_outside;
    QList<Undo> m_undo;
    QVariantList m_shown;
    QVariantMap m_question;
    QStringList m_cut;
    bool m_canPaste = false;
    int m_last = 0;
    QTimer m_tick;
    std::vector<engine::Cut> m_cuts;
    JobPtr m_alive = std::make_shared<Job>();
};

}  // namespace files
