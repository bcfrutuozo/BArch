// The Claude plan's usage, asked every five minutes (and when the panel opens) with the Claude Code login of this
// machine. The token is read from the login at each ask and never leaves this object: Claude Code refreshes it
// whenever it runs, this only reads it, as quickshell/claude/usage.py does on Linux.
#pragma once
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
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

    QNetworkAccessManager m_net;
    QPointer<QNetworkReply> m_reply;
    QVariantMap m_usage;
    QString m_error;
    bool m_loaded = false;
    double m_checkedAt = 0;
};
