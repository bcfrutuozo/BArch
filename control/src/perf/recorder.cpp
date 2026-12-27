#include "recorder.h"

#include "lightsettings.h"
#include "settingsync.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

namespace perf {

namespace {
constexpr int kLate = 3;             // seconds a frame may take to reach us
constexpr int kUndelivered = 2;      // the last ones of a game that closed
constexpr int kEverySeconds = 60;
constexpr int kSettled = 30;         // seconds of play until the window is the one it plays in
constexpr int kLeast = 45;           // seconds of play: less is a game opened by mistake
constexpr qsizetype kMostWaiting = 4 << 20;          // without a disk to write on
}  // namespace

QString folder() {
    const QString asked = qEnvironmentVariable("BARCH_PERF_DIR");
    if (!asked.isEmpty()) return asked;
    const QString shared = settingsync::folder();
    return shared.isEmpty() ? QDir::homePath() + "/.local/state/barch/performance" : QFileInfo(shared).path() + "/performance";
}

QString confPath() { return qEnvironmentVariable("BARCH_PERF_CONF", QDir::homePath() + "/.config/barch/performance.json"); }

bool wanted(const QString &exe, const QString &path, bool looksLikeGame) {
    const QJsonObject conf = lightsettings::readJson(confPath());
    if (!conf["record"].toBool(true)) return false;
    static const QStringList launchers{"steam.exe", "steam", "steamwebhelper.exe", "steamwebhelper", "gameoverlayui.exe", "battle.net.exe", "battle.net launcher.exe", "agent.exe", "idtechlauncher.exe"};
    if (launchers.contains(exe, Qt::CaseInsensitive)) return false;
    const auto has = [&](const char *key) {
        for (const QJsonValue &v : conf[key].toArray())
            if (const QString s = v.toString(); !s.isEmpty() && (s.compare(exe, Qt::CaseInsensitive) == 0 || s.compare(path, Qt::CaseInsensitive) == 0)) return true;
        return false;
    };
    return !has("never") && (looksLikeGame || has("also"));
}

Recorder::~Recorder() { stop(); }

void Recorder::start() {
    m_timer = new QTimer(this);
    m_timer->setTimerType(Qt::CoarseTimer);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, &Recorder::tick);
    m_machine = m_make([this] { look(); });
    look();
}

void Recorder::stop() {
    finish();
    m_machine.reset();
}

// the program in front changed
void Recorder::look() {
    if (!m_machine) return;
    const Found f = m_machine->front();
    if (!f.pid || (m_game && f == m_found)) return;
    finish();
    m_began = QDateTime::currentMSecsSinceEpoch();
    m_clock.start();
    m_game = m_machine->open(f);
    if (!m_game) return;
    m_found = f;
    m_session = std::make_unique<Session>();
    if (!m_nvml) m_nvml = std::make_unique<Nvml>();
    m_second = 0;
    m_written = 0;
    m_seen = 0;
    m_about = {};
    Load first;
    m_game->read(first);          // the use is counted from here
    if (m_card) m_card(first);          // it begins to listen
    m_timer->start();
}

void Recorder::tick() {
    if (!m_game) return;
    if (!m_game->alive()) return finish();
    bool drew = false;
    for (const double at : m_game->frames()) {
        m_session->frame(at);
        drew = true;
    }
    const int64_t now = m_clock.elapsed() / 1000;
    if (now == m_second) return;          // the timer came a little early
    Load l;
    m_game->read(l);
    if (!m_card || !m_card(l)) m_nvml->read(l);
    l.front = m_machine->front() == m_found;
    // a timer that came late once: the reading stands for the seconds it covers, unless the machine slept
    for (int64_t s = now - m_second <= 3 ? m_second : now - 1; s < now; s++) m_session->load(s, l);
    m_second = now;
    if (drew && l.front && ++m_seen == kSettled) m_about = m_game->about();
    if (now - m_written < kEverySeconds + kLate) return;
    if (wanted(m_found.exe, m_found.path, true)) write(false);
    else finish();          // turned off, or this game just was
}

void Recorder::write(bool end) {
    const int64_t until = m_second - (end ? kUndelivered : kLate);
    const std::string line = m_session->take(until);
    m_written = until;
    if (!line.empty()) m_waiting += QByteArray::fromStdString(line) + '\n';
    if (m_seen < kLeast || (m_waiting.isEmpty() && !end)) {
        if (m_waiting.size() > kMostWaiting) m_waiting.clear();          // hours behind another window
        return;
    }

    QByteArray out;
    if (m_file.isEmpty()) {
        QJsonObject head = m_machine->about();
        for (auto i = m_about.begin(); i != m_about.end(); ++i) head[i.key()] = i.value();
        head["v"] = 1;
        head["began"] = m_began / 1000.0;
        head["exe"] = m_found.exe;
        head["path"] = QString(m_found.path).replace('\\', '/');
        head["gpu"] = QString::fromStdString(m_nvml->name());
        head["driver"] = QString::fromStdString(m_nvml->driver());
        const QString dir = folder();
        QDir().mkpath(dir);
        m_file = dir + '/' + QDateTime::fromMSecsSinceEpoch(m_began).toString("yyyyMMdd-HHmmss") + '-' + head["system"].toString() + '-'
                 + QFileInfo(m_found.exe).completeBaseName().replace(QRegularExpression("[^a-z0-9]+"), "-") + ".jsonl";
        out = QJsonDocument(head).toJson(QJsonDocument::Compact) + '\n';
        emit recording(m_file);
    }
    out += m_waiting;
    if (end) out += "{\"end\":" + QByteArray::number(QDateTime::currentSecsSinceEpoch()) + "}\n";
    QFile f(m_file);
    if (f.open(QIODevice::WriteOnly | QIODevice::Append) && f.write(out) == out.size()) m_waiting.clear();
    else {
        qWarning() << "performance: could not write" << m_file << f.errorString();
        if (!f.size()) m_file.clear();
        if (m_waiting.size() > kMostWaiting) m_waiting.clear();
    }
}

void Recorder::finish() {
    if (!m_game) return;
    m_timer->stop();
    for (const double at : m_game->frames()) m_session->frame(at);
    write(true);
    m_game.reset();
    m_session.reset();
    m_file.clear();
    m_waiting.clear();
    m_found = {};
}

Background::Background(std::function<bool(Load &)> card) : m_recorder(new Recorder(Machine::make, std::move(card))) {
    m_recorder->moveToThread(&m_thread);
    QObject::connect(&m_thread, &QThread::started, m_recorder, &Recorder::start);
    QObject::connect(&m_thread, &QThread::finished, m_recorder, &QObject::deleteLater);
    m_thread.start(QThread::LowestPriority);
}

Background::~Background() { end(); }

void Background::end() {
    if (!m_thread.isRunning()) return;
    QMetaObject::invokeMethod(m_recorder, &Recorder::stop, Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
}

}  // namespace perf
