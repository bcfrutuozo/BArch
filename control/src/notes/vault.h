// The folder of notes: plain Markdown files, so any program and the cloud read them too. Every write goes through one thread, in
// order, apart first and then over the old one; what somebody else wrote in between is kept beside it, never lost.
#pragma once
#include "text.h"

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QThreadPool>
#include <QTimer>
#include <QVariant>
#include <qqmlregistration.h>

#include <memory>

class QFileSystemWatcher;

namespace notes {

class Vault : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(QString extra MEMBER m_extra NOTIFY folderChanged)          // a note that lives elsewhere: the bar's quick one
    Q_PROPERTY(QVariantList list READ list NOTIFY listChanged)          // [{path, title, about, when, pinned, folder, done, tasks}]
    Q_PROPERTY(QVariantList tags READ tags NOTIFY listChanged)          // [{name, count}]
    Q_PROPERTY(QVariantList tasks READ tasks NOTIFY listChanged)          // every open one: [{path, title, line, text, due, late}], by day and then by note
    Q_PROPERTY(QStringList folders READ folders NOTIFY listChanged)          // inside the notes' one
    Q_PROPERTY(QString within READ within WRITE setWithin NOTIFY queryChanged)          // only that folder
    Q_PROPERTY(int count READ count NOTIFY listChanged)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(QString tag READ tag WRITE setTag NOTIFY queryChanged)
    Q_PROPERTY(QStringList pinned MEMBER m_pinned WRITE setPinned NOTIFY queryChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY listChanged)

public:
    explicit Vault(QObject *parent = nullptr);
    ~Vault() override;
    QString folder() const { return m_folder; }
    void setFolder(const QString &f);
    QVariantList list() const { return m_list; }
    QVariantList tags() const { return m_tags; }
    QVariantList tasks() const;
    QStringList folders() const { return m_folders; }
    QString within() const { return m_within; }
    void setWithin(const QString &w) { if (w != m_within) { m_within = w; emit queryChanged(); arrange(); } }
    int count() const { return int(m_all.size()); }
    bool ready() const { return m_ready; }
    QString query() const { return m_query; }
    void setQuery(const QString &q) { if (q != m_query) { m_query = q; emit queryChanged(); arrange(); } }
    QString tag() const { return m_tag; }
    void setTag(const QString &t) { if (t != m_tag) { m_tag = t; emit queryChanged(); arrange(); } }
    void setPinned(const QStringList &p) { if (p != m_pinned) { m_pinned = p; emit queryChanged(); arrange(); } }

    Q_INVOKABLE void open(const QString &path);          // answered by opened
    Q_INVOKABLE void write(const QString &path, const QString &text);
    Q_INVOKABLE void settle(const QString &path, const QString &text);          // when it is left: the file takes the title's name
    Q_INVOKABLE QString create(const QString &title);          // its path
    Q_INVOKABLE QString today();          // the day's note, made if there is none: its path
    Q_INVOKABLE void tickTask(const QString &path, int line, const QString &task);
    Q_INVOKABLE void moveTo(const QString &path, const QString &folder);          // of the notes' folder; "" is itself. Answered by renamed
    Q_INVOKABLE QVariantList headingsIn(const QString &text) const;          // [{level, at, text}]
    Q_INVOKABLE QVariantList placesIn(const QString &text, const QString &what) const;
    Q_INVOKABLE void versions(const QString &path, bool backup, const QJSValue &done);          // agent/versions.py's: done([{kind, id, when, what}])
    Q_INVOKABLE void version(const QString &path, const QString &kind, const QString &id, const QJSValue &done);          // done(text, error)
    Q_INVOKABLE void throwAway(const QString &path);
    Q_INVOKABLE QString byTitle(const QString &title) const;          // where a [[link]] goes, or nothing
    Q_INVOKABLE QVariantList linkedFrom(const QString &path) const;          // [{path, title}]
    Q_INVOKABLE QString keepPicture(const QString &path);          // the clipboard's picture into attachments/: what to write, or nothing
    Q_INVOKABLE void finish();          // waits for what is still being written
    Q_INVOKABLE QVariantMap edit(const QString &what, const QString &text, int from, int to, const QString &mark = {}) const;          // text.h's: {any, from, to, with, cursor, end}
    Q_INVOKABLE QString titled(const QString &text) const { return titleOf(text, {}); }
    Q_INVOKABLE QString linkAt(const QString &text, int at) const;          // the [[note]] or address there
    Q_INVOKABLE int words(const QString &text) const;

signals:
    void folderChanged();
    void listChanged();
    void queryChanged();
    void opened(const QString &path, const QString &text);          // also when it changed outside
    void renamed(const QString &from, const QString &to);
    void told(const QString &text, bool bad);

private:
    struct Note { QString path, title, folded, text, folder; qint64 when = 0; QStringList tags, links; Tasks tasks; QList<Task> open; };
    struct Shared { QHash<QString, QString> known; };          // what each file held when last read or written here; only for the writer's thread
    void look();
    void arrange();
    static Note read(const QString &path, const QString &root, const QString &text, qint64 when);

    QString m_folder, m_extra, m_query, m_tag, m_open, m_within;
    QStringList m_folders, m_pinned, m_made;          // made: here, just now
    QHash<QString, Note> m_all;
    QVariantList m_list, m_tags;
    bool m_ready = false;
    QFileSystemWatcher *m_watch;
    QTimer *m_soon;
    QThreadPool m_writer;
    std::shared_ptr<Shared> m_shared = std::make_shared<Shared>();
    std::shared_ptr<bool> m_gone = std::make_shared<bool>(false);
};

}  // namespace notes
