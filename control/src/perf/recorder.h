// Records every game by itself: the frames, the game's processor and memory use, the graphics card (session.h), one
// file a session in BArch/performance on the games' disk, which both systems see (docs/performance.md). It sleeps until
// a program comes to the front; while a game is open it wakes once a second and writes once a minute.
// It lives in barch-lightsd, in a thread of its own.
#pragma once
#include "game.h"
#include "nvml.h"

#include <QElapsedTimer>
#include <QObject>
#include <QThread>
#include <QTimer>

#include <memory>

namespace perf {

QString folder();          // where the sessions go, on the games' disk when there is one
QString confPath();        // ~/.config/barch/performance.json: {"record": true, "never": ["x.exe"], "also": ["y.exe"]}
bool wanted(const QString &exe, const QString &path, bool looksLikeGame);

class Recorder : public QObject {
    Q_OBJECT
public:
    // card: the use of the whole machine from whoever reads it already (barch-sensors); false, and the graphics card is asked here
    explicit Recorder(std::function<std::unique_ptr<Machine>(std::function<void()>)> machine = Machine::make, std::function<bool(Load &)> card = {}) : m_make(std::move(machine)), m_card(std::move(card)) {}
    ~Recorder() override;

public slots:
    void start();          // in its thread
    void stop();

signals:
    void recording(const QString &file);

private:
    void look();
    void tick();
    void write(bool end);
    void finish();

    std::function<std::unique_ptr<Machine>(std::function<void()>)> m_make;
    std::function<bool(Load &)> m_card;
    std::unique_ptr<Machine> m_machine;
    std::unique_ptr<Game> m_game;
    std::unique_ptr<Nvml> m_nvml;
    std::unique_ptr<Session> m_session;
    Found m_found;
    QJsonObject m_about;              // its version, window and screen
    QString m_file;
    qint64 m_began = 0;               // epoch, ms
    QElapsedTimer m_clock;
    int64_t m_second = 0, m_written = 0;
    int m_seen = 0;                   // seconds with frames in front
    QByteArray m_waiting;             // lines not written yet
    QTimer *m_timer = nullptr;
};

// the recorder in a thread of its own, at the lowest priority
class Background {
public:
    explicit Background(std::function<bool(Load &)> card = {});
    ~Background();
    void end();          // closes the session that is open; at a shutdown too

private:
    QThread m_thread;
    Recorder *m_recorder;
};

}  // namespace perf
