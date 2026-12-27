// The sensors over time, for the window: now, the least, the most, the average, the last hour, a file of it all, and limits to warn about.
#pragma once
#include "sensors.h"

#include <QAbstractListModel>
#include <QFile>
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

class Board : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(int every READ every WRITE setEvery NOTIFY runningChanged)          // milliseconds
    Q_PROPERTY(int count READ rowCount NOTIFY changed)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY wishChanged)
    Q_PROPERTY(QStringList closed READ closed WRITE setClosed NOTIFY wishChanged)          // the devices folded
    Q_PROPERTY(QVariantMap limits READ limits WRITE setLimits NOTIFY wishChanged)          // key -> what to warn above
    Q_PROPERTY(double since READ since NOTIFY changed)          // when the counting began
    Q_PROPERTY(QString log READ log NOTIFY logChanged)          // the file being written, or nothing
    Q_PROPERTY(QStringList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(QString slowed READ slowed NOTIFY changed)          // why the graphics card goes no faster
    Q_PROPERTY(int hot READ hot NOTIFY changed)          // how many are at their limit

public:
    explicit Board(QObject *parent = nullptr);
    ~Board() override;
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole, "row"}}; }
    bool running() const { return m_timer->isActive(); }
    void setRunning(bool on);
    int every() const { return m_timer->interval(); }
    void setEvery(int ms) { m_timer->setInterval(std::max(500, ms)); emit runningChanged(); }
    QString filter() const { return m_filter; }
    void setFilter(const QString &f) { if (f != m_filter) { m_filter = f; arrange(); emit wishChanged(); } }
    QStringList closed() const { return m_closed; }
    void setClosed(const QStringList &c) { if (c != m_closed) { m_closed = c; arrange(); emit wishChanged(); } }
    QVariantMap limits() const { return m_limits; }
    void setLimits(const QVariantMap &l) { m_limits = l; for (Track &t : m_all) t.over = 0; emit wishChanged(); arrange(); }
    double since() const { return m_since; }
    QString slowed() const { return m_slowed; }
    QString log() const { return m_file.isOpen() ? m_file.fileName() : QString(); }
    QStringList devices() const { return m_devices; }
    int hot() const;

    Q_INVOKABLE QVariantMap at(const QString &key) const;
    Q_INVOKABLE QVariantList of(const QString &device) const;          // its readings, in order
    Q_INVOKABLE QVariantList past(const QString &key, double seconds) const;          // [{t, v}]
    Q_INVOKABLE QVariantList between(const QString &key, double from, double to) const;          // the same of a period
    Q_INVOKABLE QVariantMap said(const QString &key, double from, double to) const;
    Q_INVOKABLE QVariantList values(const QString &key, int most) const;          // the last ones, only what they said
    Q_INVOKABLE void reset();
    Q_INVOKABLE void fold(const QString &device);
    Q_INVOKABLE void foldAll(bool on) { setClosed(on ? m_devices : QStringList()); }
    Q_INVOKABLE bool startLog(const QString &folder);
    Q_INVOKABLE void stopLog();
    Q_INVOKABLE QString text() const;          // everything as a table, to be pasted

signals:
    void runningChanged();
    void changed();
    void wishChanged();
    void logChanged();
    void devicesChanged();
    void crossed(const QString &name, const QString &kind, double value, double limit);

private:
    struct Row { QString key; bool head = false; };          // a head's key is its device
    void ask();
    void take(const QList<Reading> &l);
    void arrange();
    void write(double at);
    QVariantMap map(const Track &t) const;

    std::shared_ptr<Sources> m_sources;
    QString m_slowed;
    QThread *m_thread;
    QObject *m_there;
    QTimer *m_timer;
    bool m_busy = false;
    QHash<QString, Track> m_all;
    QStringList m_order, m_devices, m_closed, m_columns;
    QList<Row> m_rows;
    QString m_filter;
    QVariantMap m_limits;
    QFile m_file;
    double m_since = 0;
    std::shared_ptr<bool> m_gone = std::make_shared<bool>(false);
};

}  // namespace monitor
