// barch-reportd (Windows): what this PC says of itself to the collector on the NAS (server/collector), with no window:
// the power supply, read every five seconds and sent as one average a minute with its minimum and maximum. Nothing is
// written to the disk; while the NAS does not answer the minutes wait in memory, a day of them at most.
// BArch Control starts it and registers it at logon (History, "This PC"). On Linux barch-events knows the machine.
#include "minute.h"
#include "psu.h"
#include "reportsettings.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QWinEventNotifier>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <deque>

namespace {

constexpr int kEveryMs = 5000;
constexpr int kAbsentMs = 60000;         // no PSU there: asked less
constexpr size_t kKeep = 1440;
constexpr size_t kBatch = 200;
constexpr int64_t kRefusedS = 600;       // a refused token is not tried every minute

QJsonObject toJson(const report::Minute &m) {
    QJsonObject metrics;
    for (const auto &[name, v] : m.values)
        metrics[QString::fromStdString(name)] = QJsonObject{{"avg", v.avg()}, {"min", v.min}, {"max", v.max}, {"n", v.n}};
    return {{"ts", m.ts}, {"metrics", metrics}};
}

class Reporter : public QObject {
public:
    Reporter() {
        m_timer.setTimerType(Qt::CoarseTimer);
        connect(&m_timer, &QTimer::timeout, this, &Reporter::tick);
        m_timer.start(kEveryMs);
        tick();
    }

private:
    void tick() {
        const int64_t now = QDateTime::currentSecsSinceEpoch(), minute = report::minuteOf(now);
        if (m_minute.ts && m_minute.ts != minute) {          // one with no readings still says the PC was on
            m_queue.push_back(m_minute);
            if (m_queue.size() > kKeep) m_queue.pop_front();
            m_minute = {};
        }
        m_minute.ts = minute;
        int wait = kEveryMs;
        try {
            m_minute.add(psu::metrics(psu::summarize(psu::read(false))));
        } catch (const std::exception &) {
            wait = kAbsentMs;
        }
        if (m_timer.interval() != wait) m_timer.start(wait);
        send(now);
    }

    void send(int64_t now) {
        if (m_queue.empty() || m_sending || now < m_next) return;
        const auto conf = reportsettings::read();
        m_next = now + 55;
        if (!conf.ok()) return;
        QJsonArray samples;
        const size_t count = std::min(m_queue.size(), kBatch);
        for (size_t i = 0; i < count; i++) samples.append(toJson(m_queue[i]));
        const int64_t last = m_queue[count - 1].ts;
        QNetworkRequest req(QUrl(conf.url + "/api/push"));
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        req.setRawHeader("X-Barch-Token", conf.token.toUtf8());
        req.setTransferTimeout(10000);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);          // the token goes nowhere else
        const QJsonObject body{{"host", conf.host}, {"system", "windows"}, {"samples", samples}};
        m_sending = true;
        QNetworkReply *reply = m_net.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
        connect(reply, &QNetworkReply::finished, this, [this, reply, last] {
            m_sending = false;
            reply->deleteLater();
            const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (code == 401) m_next = QDateTime::currentSecsSinceEpoch() + kRefusedS;
            if (code != 200 && code != 400) return;          // 400: it will never be taken, so it must not block the rest
            while (!m_queue.empty() && m_queue.front().ts <= last) m_queue.pop_front();
            if (!m_queue.empty()) m_next = 0;                // catching up
        });
    }

    QNetworkAccessManager m_net;
    QTimer m_timer;
    report::Minute m_minute;
    std::deque<report::Minute> m_queue;
    int64_t m_next = 0;
    bool m_sending = false;
};

}  // namespace

int main(int argc, char *argv[]) {
    const HANDLE mutex = CreateMutexW(nullptr, TRUE, reportsettings::kMutex);
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    const HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, reportsettings::kStop);
    if (!stop) return 1;

    QCoreApplication app(argc, argv);
    QWinEventNotifier leave(stop);
    QObject::connect(&leave, &QWinEventNotifier::activated, &app, &QCoreApplication::quit);
    Reporter r;
    return QCoreApplication::exec();
}
