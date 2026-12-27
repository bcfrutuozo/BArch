#include "psumodel.h"

#include "psu.h"
#ifdef __linux__
#include "feed.h"
#endif

#include <QDateTime>
#include <QTimer>

#include <algorithm>
#include <stdexcept>

namespace {

constexpr int kEveryMs = 1000;
constexpr int kHistory = 600;             // ten minutes
constexpr int kConfigEvery = 30;

QVariantMap rail(const char *name, const psu::Rail &r) { return {{"name", name}, {"volts", r.volts}, {"amps", r.amps}}; }

QVariantMap toMap(const psu::Snapshot &s) {
    QVariantList connectors, problems;
    for (const auto &c : s.connectors) {
        QVariantList pins;
        for (double p : c.pins) pins.append(p);
        connectors.append(QVariantMap{{"n", c.n}, {"pins", pins}, {"avg", c.avg}, {"max", c.max}, {"spread", c.spread}, {"hot", c.hot},
                                      {"watts", c.watts}, {"inUse", c.inUse}, {"safeguard", c.safeguard ? QVariant(*c.safeguard) : QVariant()}});
    }
    for (const auto &p : s.problems) problems.append(QString::fromStdString(p));
    QVariantMap m{{"model", QString::fromStdString(s.model)}, {"outW", s.outW}, {"eff", s.eff}, {"temp", s.temp}, {"fan", s.fan},
                  {"inW", s.inW ? QVariant(*s.inW) : QVariant()}, {"connectors", connectors}, {"problems", problems},
                  {"rails", QVariantList{rail("12 V", s.v12), rail("5 V", s.v5), rail("3.3 V", s.v33)}},
                  {"pinRating", psu::kPinRatingA}, {"pinAlarm", psu::kPinAlarmA}, {"uneven", psu::kUnevenA}, {"hotC", psu::kHotC}};
    if (s.config)
        m["config"] = QVariantMap{{"enabled", s.config->enabled}, {"wireA", s.config->wireA}, {"unevenA", s.config->unevenA},
                                  {"wireS", s.config->wireS}, {"unevenS", s.config->unevenS}, {"cutoffS", s.config->cutoffS}};
    return m;
}

}  // namespace

psu::Raw PsuWorker::ask(bool config) {
#ifdef __linux__          // barch-sensors reads it once, for this and everything else (src/sensors)
    if (!m_live) m_live = std::make_shared<monitor::Live>("BArch Control, the power supply", "psu", kEveryMs);
    if (const auto o = m_live->now(1500)) {
        if (const auto raw = monitor::rawFrom(*o)) return *raw;
        throw std::runtime_error((*o)["error"].toString().toStdString());
    }
#endif
    return psu::read(config);
}

void PsuWorker::sample() {
    try {
        const bool config = m_count++ % kConfigEvery == 0;
        QVariantMap m = toMap(psu::summarize(ask(config)));
        if (m.contains("config")) {
            m_config = m["config"].toMap();
            m_protectionOff = !m_config["enabled"].toBool();
        } else if (!m_config.isEmpty()) {          // between two askings the last answer holds
            m["config"] = m_config;
            if (m_protectionOff) {
                QVariantList p = m["problems"].toList();
                p.append(QStringLiteral("the PSU's Safeguard+ protection is off"));
                m["problems"] = p;
            }
        }
        emit read(m);
    } catch (const std::exception &e) {
        m_count = 0;
        m_config.clear();
        m_protectionOff = false;
        emit failed(QString::fromUtf8(e.what()));
    }
}

Psu::Psu(QObject *parent) : QObject(parent) {
    auto *worker = new PsuWorker;
    worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(this, &Psu::wanted, worker, &PsuWorker::sample);
    connect(worker, &PsuWorker::read, this, &Psu::onRead);
    connect(worker, &PsuWorker::failed, this, &Psu::onFailed);
    m_thread.setObjectName("psu");
    m_thread.start();
}

Psu::~Psu() {
    m_thread.quit();
    m_thread.wait();
}

void Psu::setActive(bool active) {
    if (active == m_active) return;
    m_active = active;
    emit activeChanged();
    if (m_active && !m_waiting) {
        m_waiting = true;
        emit wanted();
    }
}

void Psu::next() {
    QTimer::singleShot(kEveryMs, this, [this] {
        if (m_active) emit wanted();
        else m_waiting = false;
    });
}

void Psu::onRead(const QVariantMap &snapshot) {
    m_snap = snapshot;
    m_error.clear();
    QVariantList wires;
    double wire = 0;
    for (const QVariant &v : snapshot["connectors"].toList()) {
        const auto c = v.toMap();
        if (!c["inUse"].toBool()) continue;
        if (c["max"].toDouble() >= wire) {          // the connector that carries the most is the one drawn
            wire = c["max"].toDouble();
            wires = c["pins"].toList();
        }
    }
    m_history.append(QVariantMap{{"t", QDateTime::currentMSecsSinceEpoch() / 1000.0}, {"out", snapshot["outW"]}, {"in", snapshot["inW"]},
                                 {"temp", snapshot["temp"]}, {"wire", wire}, {"pins", wires}});
    if (m_history.size() > kHistory) m_history.removeFirst();
    // the charts are drawn whole: every reading at first, every fifth once they are long
    if (m_history.size() < 120 || ++m_sinceDraw >= 5) {
        m_sinceDraw = 0;
        emit historyChanged();
    }
    addPeaks();
    emit changed();
    next();
}

void Psu::onFailed(const QString &error) {
    m_error = error;
    emit changed();
    next();
}

void Psu::addPeaks() {
    const auto up = [this](const QString &key, double v) { m_peaks[key] = std::max(v, m_peaks.value(key, 0.0).toDouble()); };
    up("outW", m_snap["outW"].toDouble());
    up("temp", m_snap["temp"].toDouble());
    for (const QVariant &v : m_snap["connectors"].toList()) {
        const auto c = v.toMap();
        up("wire", c["max"].toDouble());
        up("spread", c["spread"].toDouble());
    }
}

void Psu::resetPeaks() {
    m_peaks.clear();
    if (!m_snap.isEmpty()) addPeaks();
    emit changed();
}
