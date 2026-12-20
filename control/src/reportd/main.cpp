// barch-reportd (Windows): what this PC says of itself to the collector on the NAS (server/collector), with no window:
// the power supply, read every five seconds, and the graphics card every second (src/reportd/gpusample.h: clock, power,
// temperature, the driver's errors), sent as one average a minute with its minimum and maximum; what is wrong
// with it (a 12V-2x6 wire overloaded or uneven, its own protection, heat, its silence) is said at once, as on Linux.
// Nothing is written to the disk; while the NAS does not answer the minutes wait in memory, a day of them at most.
// The collector's events (the NAS, the firewalls) come back as Windows notifications, and so does its silence: it runs on
// the NAS, so nobody else can say the NAS is gone. Only what was already said is kept (notices.json, on a new event).
// BArch Control starts it and registers it at logon (History, "This PC"). On Linux barch-events knows the machine.
#include "gpusample.h"
#include "minute.h"
#include "notices.h"
#include "psu.h"
#include "reportsettings.h"
#include "toast.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QTimer>
#include <QWinEventNotifier>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <deque>

namespace {

constexpr int kEveryMs = 5000;
constexpr int kGpuEveryMs = 1000;          // a clock spike before a crash lasts little
constexpr int kAbsentMs = 60000;         // no PSU there: asked less
constexpr size_t kKeep = 1440;
constexpr size_t kBatch = 200;
constexpr int64_t kRefusedS = 600;       // a refused token is not tried every minute
constexpr int64_t kLookBackH = 168;      // events of a week are still worth saying, older ones are history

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
        m_gpuTimer.setTimerType(Qt::PreciseTimer);
        connect(&m_gpuTimer, &QTimer::timeout, this, [this] {
            roll(QDateTime::currentSecsSinceEpoch());
            m_minute.add(m_gpu.sample());
        });
        loadSeen();
        m_timer.start(kEveryMs);
        m_gpuTimer.start(kGpuEveryMs);
        tick();
    }

private:
    // a new minute: the last one goes in the queue (one with no readings still says the PC was on)
    void roll(int64_t now) {
        const int64_t minute = report::minuteOf(now);
        if (m_minute.ts && m_minute.ts != minute) {
            m_queue.push_back(m_minute);
            if (m_queue.size() > kKeep) m_queue.pop_front();
            m_minute = {};
        }
        m_minute.ts = minute;
    }

    void tick() {
        const int64_t now = QDateTime::currentSecsSinceEpoch();
        roll(now);
        int wait = kEveryMs;
        try {
            const auto snap = psu::summarize(psu::read(false));
            m_minute.add(psu::metrics(snap));
            for (const auto &a : m_psu.sample(snap)) toast::show(a.title, a.body, a.urgent);          // a wire, a protection, heat
        } catch (const std::exception &e) {
            wait = kAbsentMs;
            if (const auto a = m_psu.missed(e.what())) toast::show(a->title, a->body);
        }
        if (m_timer.interval() != wait) m_timer.start(wait);
        send(now);
    }

    static QNetworkRequest request(const reportsettings::Conf &conf, const QString &path) {
        QNetworkRequest req(QUrl(conf.url + path));
        req.setRawHeader("X-Barch-Token", conf.token.toUtf8());
        req.setTransferTimeout(10000);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);          // the token goes nowhere else
        return req;
    }

    // what happened since the last look
    void look() {
        const auto conf = reportsettings::read();
        if (!conf.ok() || m_looking) return;
        const int64_t now = QDateTime::currentSecsSinceEpoch();
        const int64_t hours = std::clamp<int64_t>((now - m_seen.ts) / 3600 + 2, 2, kLookBackH);
        m_looking = true;
        QNetworkReply *reply = m_net.get(request(conf, QString("/api/events?limit=500&range=%1h").arg(hours)));
        connect(reply, &QNetworkReply::finished, this, [this, reply] {
            m_looking = false;
            reply->deleteLater();
            if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) return;
            const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
            if (!o["ok"].toBool() || !o["events"].isArray()) return;
            std::vector<notices::Event> events;
            for (const QJsonValue &v : o["events"].toArray()) {
                notices::Event e{v["ts"].toInteger(), v["source"].toString().toStdString(), v["event"].toString().toStdString(), {}};
                const QJsonObject data = v["data"].toObject();
                for (auto it = data.begin(); it != data.end(); ++it) e.data[it.key().toStdString()] = it.value().toVariant().toString().toStdString();
                events.push_back(std::move(e));
            }
            const bool known = m_seen.known;
            const int64_t ts = m_seen.ts;
            const size_t keys = m_seen.keys.size();
            const auto fresh = m_seen.take(std::move(events));
            if (!known || ts != m_seen.ts || keys != m_seen.keys.size()) saveSeen();          // first: a crash must not say it all again
            for (const auto &n : notices::notify(fresh)) toast::show(n.title, n.body);
        });
    }

    void loadSeen() {
        QFile f(reportsettings::seenPath());
        if (!f.open(QIODevice::ReadOnly)) return;
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        if (!o["ts"].isDouble()) return;
        m_seen.known = true;
        m_seen.ts = o["ts"].toInteger();
        for (const QJsonValue &k : o["keys"].toArray()) m_seen.keys.insert(k.toString().toStdString());
    }

    void saveSeen() const {
        QJsonArray keys;
        for (const auto &k : m_seen.keys) keys.append(QString::fromStdString(k));
        QDir().mkpath(QFileInfo(reportsettings::seenPath()).absolutePath());
        QSaveFile f(reportsettings::seenPath());
        if (f.open(QIODevice::WriteOnly)) {
            f.write(QJsonDocument(QJsonObject{{"ts", qint64(m_seen.ts)}, {"keys", keys}}).toJson(QJsonDocument::Compact));
            f.commit();
        }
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
        QNetworkRequest req = request(conf, "/api/push");
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        const QJsonObject body{{"host", conf.host}, {"system", "windows"}, {"samples", samples}};
        m_sending = true;
        QNetworkReply *reply = m_net.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
        connect(reply, &QNetworkReply::finished, this, [this, reply, last] {
            m_sending = false;
            reply->deleteLater();
            const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (code == 0 && m_outage.missed()) toast::show("NAS is not answering", "The collector has been silent for three minutes.");
            if (code != 0 && m_outage.answered()) toast::show("NAS is back", "The collector answers again.");
            if (code == 200) look();
            if (code == 401) m_next = QDateTime::currentSecsSinceEpoch() + kRefusedS;
            if (code != 200 && code != 400) return;          // 400: it will never be taken, so it must not block the rest
            while (!m_queue.empty() && m_queue.front().ts <= last) m_queue.pop_front();
            if (!m_queue.empty()) m_next = 0;                // catching up
        });
    }

    QNetworkAccessManager m_net;
    QTimer m_timer;
    QTimer m_gpuTimer;
    GpuSample m_gpu;
    report::Minute m_minute;
    psu::Watch m_psu;
    std::deque<report::Minute> m_queue;
    int64_t m_next = 0;
    bool m_sending = false;
    notices::Seen m_seen;
    notices::Outage m_outage;
    bool m_looking = false;
};

}  // namespace

int main(int argc, char *argv[]) {
    const HANDLE mutex = CreateMutexW(nullptr, TRUE, reportsettings::kMutex);
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    const HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, reportsettings::kStop);
    if (!stop) return 1;

    QCoreApplication app(argc, argv);
    toast::setup();
    QWinEventNotifier leave(stop);
    QObject::connect(&leave, &QWinEventNotifier::activated, &app, &QCoreApplication::quit);
    Reporter r;
    return QCoreApplication::exec();
}
