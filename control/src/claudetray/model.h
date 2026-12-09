// The Claude plan's usage, asked every five minutes (and when the panel opens) with the Claude Code login of this
// machine. The token is read from the login at each ask and never leaves this object: Claude Code refreshes it
// whenever it runs, this only reads it, as quickshell/claude/usage.py does on Linux. When the token has expired (no
// Claude Code for hours) it has Claude Code renew it rather than renewing it here, which would rotate the refresh
// token behind Claude Code's back: a one-word request to Haiku, no tools, nothing saved, at most once in 30 minutes.
#pragma once
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QVariantMap>


class UsageModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap usage READ usage NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(bool loaded READ loaded NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(double checkedAt READ checkedAt NOTIFY changed)
public:
    explicit UsageModel(QObject *parent = nullptr);
    QVariantMap usage() const { return m_usage; }
    QString error() const { return m_error; }
    bool loaded() const { return m_loaded; }
    bool busy() const { return !m_reply.isNull(); }
    double checkedAt() const { return m_checkedAt; }

    // force: even if the last answer is younger than a minute
    Q_INVOKABLE void refresh(bool force = true);

signals:
    void changed();
    void busyChanged();

private:
    void fail(const QString &why);
    bool renew();                       // false when it may not run now (running, or tried less than 30 min ago)

    QNetworkAccessManager m_net;
    QPointer<QNetworkReply> m_reply;
    QVariantMap m_usage;
    QString m_error;
    bool m_loaded = false;
    double m_checkedAt = 0;
    QPointer<QProcess> m_renewal;
    qint64 m_renewedAt = 0;
};
