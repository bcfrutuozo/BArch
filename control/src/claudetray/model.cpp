#include "model.h"
#include "usage.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>

namespace {

constexpr const char *kUrl = "https://api.anthropic.com/api/oauth/usage";

QString credentialsPath() {
    const QString dir = qEnvironmentVariable("CLAUDE_CONFIG_DIR", QDir::homePath() + "/.claude");
    return dir + "/.credentials.json";
}

}  // namespace

UsageModel::UsageModel(QObject *parent) : QObject(parent) {}

void UsageModel::fail(const QString &why) {
    m_error = why;
    m_loaded = true;
    emit changed();
}

void UsageModel::refresh(bool force) {
    if (m_reply) return;
    if (!force && m_error.isEmpty() && QDateTime::currentMSecsSinceEpoch() - m_checkedAt < 60000) return;

    QFile f(credentialsPath());
    if (!f.open(QIODevice::ReadOnly)) return fail("No Claude Code login on this machine (~/.claude/.credentials.json): run claude and log in.");
    const QJsonObject oauth = QJsonDocument::fromJson(f.readAll()).object()["claudeAiOauth"].toObject();
    const QString token = oauth["accessToken"].toString();
    if (token.isEmpty()) return fail("No access token in the Claude Code login: run claude and log in.");

    QNetworkRequest r{QUrl(kUrl)};
    r.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    r.setRawHeader("anthropic-beta", "oauth-2025-04-20");
    r.setRawHeader("User-Agent", "barch-claude-usage/1.0");
    r.setTransferTimeout(10000);
    m_reply = m_net.get(r);
    emit busyChanged();
    connect(m_reply, &QNetworkReply::finished, this, [this, reply = m_reply.data(), oauth] {
        reply->deleteLater();
        m_reply = nullptr;
        emit busyChanged();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 401 || status == 403) return fail("The login's token expired: run claude once to refresh it.");
        if (reply->error() != QNetworkReply::NoError)
            return fail(status ? QString("Usage endpoint: HTTP %1").arg(status) : "Usage endpoint: " + reply->errorString());
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isObject()) return fail("Usage endpoint: an answer that is not JSON");
        m_usage = claude::view(oauth, doc.object(), QDateTime::currentDateTimeUtc());
        m_error.clear();
        m_loaded = true;
        m_checkedAt = QDateTime::currentMSecsSinceEpoch();
        emit changed();
    });
}
