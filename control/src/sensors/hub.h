// The one reader of the machine: takes each reading once and tells it to everyone who asked, as often as each asked. With
// nobody listening it does nothing. What it read in the last hour stays, so a window opens with its charts already drawn.
#pragma once
#include "feed.h"

#include <QLocalServer>

#include <map>

namespace monitor {

// between two tellings: the average of what goes up and down, the last of the rest. Pure
class Sum {
public:
    void add(const QList<Reading> &l);
    QList<Reading> take(const QList<Reading> &last);

private:
    QHash<QString, QPair<double, int>> m_sum;
};
void remember(Past *p, const QList<Reading> &l, double at, double seconds, double apart);          // pure
bool due(qint64 since, int every, int tick);          // pure: whether this look is one it waits for

class Hub : public QObject {
    Q_OBJECT
public:
    explicit Hub(QObject *parent = nullptr);
    bool listen();          // false: another one is already there

private:
    struct Client { QString as, want; QStringList keys; int every = 0; qint64 told = -1; Sum sum; QByteArray names; qint64 began = 0; };
    void hello();
    void hear(QLocalSocket *s);
    void pace();
    void look();
    void tell(QLocalSocket *s, const QJsonObject &o);
    QJsonObject who() const;
    QJsonObject cardOf(const QList<Reading> &l) const;

    QLocalServer m_server;
    Sources m_sources;
    std::map<QLocalSocket *, Client> m_clients;
    QTimer m_timer, m_soon;
    QElapsedTimer m_clock;
    qint64 m_last = -1000, m_small = 0, m_whole = 0, m_psuCount = 0, m_psuAt = -100000;
    std::vector<uint8_t> m_config;
    Past m_past;
};

}  // namespace monitor
