// The list of the window: programs that open into their processes, or every process alone; and what can be done to them.
#pragma once
#include "sampler.h"

#include <QAbstractListModel>
#include <QJSValue>
#include <QSet>
#include <QTimer>
#include <qqmlregistration.h>

#include <memory>

namespace monitor {

struct Row { QString key; int depth = 0; QVariantMap at; };
// the list, put in order: pure
struct Wish { QString sort = "cpu", filter; bool down = true, flat = false; QSet<QString> open; };
QList<Row> arrange(const QList<Process> &all, const Programs &programs, const Wish &wish);
QList<Process> meant(const QList<Process> &all, const Programs &programs, const Wish &wish, const QString &key);          // the processes a row stands for: with a filter, only those it lets through
QString danger(const QString &id, const QString &kind);          // what ending it would do to the session, or nothing
QString plain(const QString &name, const QString &command);          // what a command does, said short: "tab", "sound", "sync.py --all"; empty when its name says it all
// ends, stops... one process, sure that it is still the same one. Empty, or why not
QString act(int pid, quint64 start, const QString &what);
QString act(const QList<Process> &l, const QString &what);          // the same to all of a program's, the oldest first
QVariantList facts(const QList<Process> &l);          // [{k, v}] of one, or of a program. Slow
QString userName(uint id);
bool mine(const Process &p);

class Table : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)          // looks at the machine only while someone looks at the window
    Q_PROPERTY(int every MEMBER m_every WRITE setEvery NOTIFY wishChanged)          // milliseconds
    Q_PROPERTY(QString sort READ sort WRITE setSort NOTIFY wishChanged)
    Q_PROPERTY(bool down READ down WRITE setDown NOTIFY wishChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY wishChanged)
    Q_PROPERTY(bool flat READ flat WRITE setFlat NOTIFY wishChanged)
    Q_PROPERTY(bool held MEMBER m_held WRITE setHeld NOTIFY wishChanged)          // the order stays, while the hand is over it
    Q_PROPERTY(int count READ rowCount NOTIFY changed)
    Q_PROPERTY(QVariantMap machine READ machine NOTIFY changed)          // load, up, processes, threads: the rest is Board's

public:
    explicit Table(QObject *parent = nullptr);
    ~Table() override;
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole, "row"}, {Qt::UserRole + 1, "key"}}; }

    bool running() const { return m_timer->isActive(); }
    void setRunning(bool on);
    void setEvery(int ms);
    QString sort() const { return m_wish.sort; }
    void setSort(const QString &s) { if (m_wish.sort != s) { m_wish.sort = s; m_wish.down = s != "name"; again(); } }
    bool down() const { return m_wish.down; }
    void setDown(bool d) { if (m_wish.down != d) { m_wish.down = d; again(); } }
    QString filter() const { return m_wish.filter; }
    void setFilter(const QString &f) { if (m_wish.filter != f) { m_wish.filter = f; again(); } }
    bool flat() const { return m_wish.flat; }
    void setFlat(bool f) { if (m_wish.flat != f) { m_wish.flat = f; again(); } }
    void setHeld(bool h) { if (m_held != h) { m_held = h; if (!h) again(); else emit wishChanged(); } }
    QVariantMap machine() const { return m_machine; }

    Q_INVOKABLE void toggle(const QString &key);          // open or close a program
    Q_INVOKABLE QVariantMap at(const QString &key) const;
    Q_INVOKABLE int indexOf(const QString &key) const;
    Q_INVOKABLE QString keyAt(int i) const { return i >= 0 && i < m_rows.size() ? m_rows[i].key : QString(); }
    Q_INVOKABLE QVariantMap history(const QString &key) const { return m_history.value(key); }          // {cpu: [], memory: [], gpu: [], disk: [], net: []}
    Q_INVOKABLE void details(const QString &key, const QJSValue &done);          // done([{k, v}])
    // what: end, kill, pause, go, nicer, normal. done(error)
    Q_INVOKABLE void act(const QString &key, const QString &what, const QJSValue &done);

signals:
    void runningChanged();
    void wishChanged();
    void changed();

private:
    void ask();
    void take(const Look &l);
    void again() { put(arrange(m_last, m_programs, m_wish)); emit wishChanged(); }
    void put(QList<Row> rows, bool keep = false);          // keep: in the order it had
    QList<Process> of(const QString &key) const { return meant(m_last, m_programs, m_wish, key); }

    class Worker;
    std::shared_ptr<Sampler> m_sampler;
    QThread *m_thread;
    QObject *m_there;          // lives in the thread
    QTimer *m_timer;
    int m_every = 1500;
    bool m_busy = false, m_held = false;
    Wish m_wish;
    Programs m_programs;
    QList<Process> m_last;
    QList<Row> m_rows;
    QVariantMap m_machine;
    QHash<QString, QVariantMap> m_history;
    std::shared_ptr<bool> m_gone = std::make_shared<bool>(false);
};

}  // namespace monitor
