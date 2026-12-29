// The sensors over time, for the window: now, the least, the most, the average, the last hour, a file of it all, and limits to warn about.
#pragma once
#include "feed.h"
#include "sensors.h"

#include <QAbstractListModel>
#include <QFile>
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QTimer>
#include <QVariant>
#include <qqmlregistration.h>

#include <memory>

namespace monitor {

// one sensor since the counting began: pure
struct Track {
    Reading last;
    double low = 0, top = 0, sum = 0;
    qint64 count = 0;
    QList<QPair<double, float>> past;          // seconds since 1970, and what it said
    int over = 0;          // looks in a row past the limit; -1: already said
    void take(const Reading &r, double at, int keep);
    void forget() { count = 0; sum = 0; }
    QVariantMap said(double from, double to) const;          // {low, top, average, begin, end} of what it said between the two, or nothing
    double average() const { return count ? sum / double(count) : 0; }
    int state() const;          // 0 fine, 1 close to its limit, 2 at it
    bool crossed(double limit);          // true once each time it stays past the limit
};
QString cell(const QString &text);          // of a CSV
QVariantList marksOf(const QJsonArray &events);          // of what barch-events noted, what explains a chart: [{t, label, bad}], the oldest first
bool hasHistory(const QString &metric);          // Windows keeps fewer: what barch-reportd sends to the collector on the NAS
double fromMetric(const QString &metric, double v);          // what metrics.db keeps, in the unit of the reading

class Board : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(int every READ every WRITE setEvery NOTIFY runningChanged)          // milliseconds
    Q_PROPERTY(int count READ rowCount NOTIFY changed)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY wishChanged)
    Q_PROPERTY(QStringList closed READ closed WRITE setClosed NOTIFY wishChanged)          // the devices folded
    Q_PROPERTY(QStringList first READ first WRITE setFirst NOTIFY wishChanged)          // the ones kept, before every device
    Q_PROPERTY(QVariantMap limits READ limits WRITE setLimits NOTIFY wishChanged)          // key -> what to warn above
    Q_PROPERTY(double since READ since NOTIFY changed)          // when the counting began
    Q_PROPERTY(QString log READ log NOTIFY logChanged)          // the file being written, or nothing
    Q_PROPERTY(QStringList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(QString slowed READ slowed NOTIFY changed)          // why the graphics card goes no faster
    Q_PROPERTY(int hot READ hot NOTIFY changed)          // how many are at their limit
    Q_PROPERTY(QVariantMap machine READ machine NOTIFY changed)          // the few numbers at the top of the processes
    Q_PROPERTY(QVariantMap flows READ flows NOTIFY changed)          // read, write, download, upload: all disks and all networks, the last looks
    Q_PROPERTY(QVariantList marks READ marks NOTIFY marksChanged)          // [{t, label, bad}]: games opened, the mains gone, the graphics card held back
    Q_PROPERTY(bool alone READ alone NOTIFY runningChanged)          // the shared reader does not answer: it reads by itself

public:
    explicit Board(QObject *parent = nullptr);
    ~Board() override;
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole, "row"}}; }
    bool running() const { return m_on; }
    bool alone() const { return m_timer->isActive(); }
    void setRunning(bool on);
    int every() const { return m_timer->interval(); }
    void setEvery(int ms) { m_timer->setInterval(std::max(500, ms)); m_feed.setEvery(std::max(500, ms)); emit runningChanged(); }
    QString filter() const { return m_filter; }
    void setFilter(const QString &f) { if (f != m_filter) { m_filter = f; arrange(); emit wishChanged(); } }
    QStringList closed() const { return m_closed; }
    void setClosed(const QStringList &c) { if (c != m_closed) { m_closed = c; arrange(); emit wishChanged(); } }
    QStringList first() const { return m_first; }
    void setFirst(const QStringList &f) { if (f != m_first) { m_first = f; arrange(); emit wishChanged(); } }
    QVariantMap limits() const { return m_limits; }
    void setLimits(const QVariantMap &l) { m_limits = l; for (Track &t : m_all) t.over = 0; emit wishChanged(); arrange(); }
    double since() const { return m_since; }
    QString slowed() const { return m_slowed; }
    QString log() const { return m_file.isOpen() ? m_file.fileName() : QString(); }
    QStringList devices() const { return m_devices; }
    int hot() const;
    QVariantMap machine() const { return m_machine; }
    QVariantMap flows() const { return m_flows; }

    Q_INVOKABLE QVariantMap at(const QString &key) const;
    Q_INVOKABLE QVariantList of(const QString &device) const;          // its readings, in order
    Q_INVOKABLE QVariantList past(const QString &key, double seconds) const;          // [{t, v}]
    Q_INVOKABLE QVariantList between(const QString &key, double from, double to) const;          // the same of a period
    // the same from the history barch-events keeps (metrics.db; on Windows the collector on the NAS), for more than the hour that is here. It loads by itself
    // and says longerCame(): an empty list until then. kept(): whether it is in there at all
    Q_INVOKABLE QVariantList longer(const QString &key, double seconds);
    Q_INVOKABLE QVariantMap saidLonger(const QString &key, double seconds) const;
    Q_INVOKABLE bool kept(const QString &key) const { const auto t = m_all.constFind(key); return t != m_all.cend() && hasHistory(t->last.metric); }
    Q_INVOKABLE QVariantMap said(const QString &key, double from, double to) const;
    Q_INVOKABLE QVariantList values(const QString &key, int most) const;          // the last ones, only what they said
    // rows over time, for a map of them: each row the highest of its keys in every column, -1 where nothing was said
    Q_INVOKABLE QVariantList rows(const QVariantList &keys, double from, double to, int columns) const;
    QVariantList marks() const { return m_events + m_held; }
    Q_INVOKABLE void lookBack(double seconds);          // asks what happened in them: marksChanged()
    Q_INVOKABLE void reset();
    Q_INVOKABLE void fold(const QString &device);
    Q_INVOKABLE void foldAll(bool on) { setClosed(on ? m_devices : QStringList()); }
    Q_INVOKABLE bool startLog(const QString &folder);
    Q_INVOKABLE void stopLog();
    Q_INVOKABLE QString text() const;          // everything as a table, to be pasted

signals:
    void runningChanged();
    void changed();
    void longerCame();
    void marksChanged();
    void wishChanged();
    void logChanged();
    void devicesChanged();
    void crossed(const QString &name, const QString &kind, double value, double limit);

private:
    struct Row { QString key; bool head = false; };          // a head's key is its device
    void ask();
    void take(const QList<Reading> &l, double at);
    void remembered(const Past &p);
    void sum(const QList<Reading> &l);
    void arrange();
    void write(double at);
    QVariantMap map(const Track &t) const;

    struct Longer { QVariantList points; double low = 0, top = 0, average = 0; qint64 at = 0; bool busy = false; };
    void heard(const QString &id, const QString &metric, const QByteArray &answer);
    QNetworkAccessManager *m_net = nullptr;          // Windows: to the collector
    Feed m_feed;
    Past m_before;          // of what has not said anything here yet
    QHash<QString, Longer> m_longer;          // key and period
    QVariantMap m_machine, m_flows;
    QVariantList m_events, m_held;          // from the daemon; what the graphics card said here
    bool m_asking = false;
    bool m_on = false;
    std::shared_ptr<Sources> m_sources;
    QString m_slowed;
    QThread *m_thread;
    QObject *m_there;
    QTimer *m_timer;
    bool m_busy = false;
    QHash<QString, Track> m_all;
    QStringList m_order, m_devices, m_closed, m_first, m_columns;
    QList<Row> m_rows;
    QString m_filter;
    QVariantMap m_limits;
    QFile m_file;
    double m_since = 0, m_seen = 0;
    std::shared_ptr<bool> m_gone = std::make_shared<bool>(false);
};

}  // namespace monitor
