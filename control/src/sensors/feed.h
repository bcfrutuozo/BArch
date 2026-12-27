// What barch-sensors tells, for whoever shows it: the one place where the machine's readings are taken is that service
// (hub.h), and everything else asks it over its socket. docs/monitor.md, "One reader for all".
#pragma once
#include "psu.h"
#include "sensors.h"

#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QTimer>

#include <optional>

namespace monitor {

QString sensorsSocket();          // $XDG_RUNTIME_DIR/barch-sensors.sock, or $BARCH_SENSORS

// ---- the lines, both ways: pure
using Past = QHash<QString, QList<QPair<double, float>>>;          // of each key: when, and what it said
QJsonObject names(const QList<Reading> &l);
QJsonObject now(const QList<Reading> &l, double at, const QString &slowed);
QJsonObject pastOf(const Past &p, double from);
Past parsePast(const QJsonObject &o);
QList<Reading> named(const QJsonObject &names);
bool fill(QList<Reading> *l, const QJsonObject &now);          // false: they are not of the same list
QJsonObject basic(const QList<Reading> &l, const QString &card, double at);          // the few numbers of the bar, by name
QJsonObject rawOf(const psu::Raw &r, const std::vector<uint8_t> &config, const QString &error, double at);
std::optional<psu::Raw> rawFrom(const QJsonObject &o);

// want: all (every reading), basic (the bar's few), card (nvidia-smi's names), psu (its raw answers)
class Feed : public QObject {
    Q_OBJECT
public:
    Feed(QString as, QString want, int every, QObject *parent = nullptr);
    ~Feed() override { m_on = false; m_socket.disconnect(this); m_socket.abort(); }          // it says nothing while whoever listens is going away
    void start(double past = 0);          // past: how many seconds of what was already read to bring
    void stop();
    void setEvery(int ms);
    bool on() const { return m_on; }
    bool connected() const { return m_socket.state() == QLocalSocket::ConnectedState; }
    bool wait(int ms);          // blocks until something is told: for a thread with nothing else to do

signals:
    void took(const QList<monitor::Reading> &l, double at, const QString &slowed);
    void remembered(const monitor::Past &past);
    void said(const QJsonObject &o);          // basic, card, psu
    void lost();          // the service is not there; it goes on trying

private:
    void ask();
    void hear();
    QLocalSocket m_socket;
    QTimer m_again;
    QString m_as, m_want;
    int m_every;
    double m_past = 0;
    bool m_on = false, m_told = false;
    QList<Reading> m_list;
};

// the last thing told, for code that asks when it needs it: it listens from the first question on, and stops when none comes
class Live : public QObject {
    Q_OBJECT
public:
    Live(QString as, QString want, int every, QObject *parent = nullptr);
    std::optional<QJsonObject> now(int wait = 0);          // nothing: the service does not answer

private:
    Feed m_feed;
    QTimer m_idle;
    QJsonObject m_last;
    QElapsedTimer m_at;
    int m_every;
};

}  // namespace monitor
