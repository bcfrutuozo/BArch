// barch-perf: the recorder of barch-lightsd in a terminal, to try it: says which file it writes, ends with Ctrl+C or
// after the seconds given; with a process's number and its program, measures that one, wherever it is and whatever it is.
//     barch-perf [seconds [pid program.exe]]
// On Windows it needs an Administrator's terminal, and barch-lightsd not recording meanwhile.
#include "recorder.h"
#ifdef __linux__
#include "listen_linux.h"
#endif

#include <QCoreApplication>
#include <QTimer>

#include <csignal>
#include <cstdio>

// the real machine, with one process always in front
class Pinned : public perf::Machine {
public:
    Pinned(std::function<void()> changed, qint64 pid, const QString &exe) : m_real(make(std::move(changed))), m_found{pid, exe, exe} {}
    perf::Found front() override { return m_found; }
    std::unique_ptr<perf::Game> open(const perf::Found &f) override { return m_real->open(f); }
    QJsonObject about() override { return m_real->about(); }

private:
    std::unique_ptr<perf::Machine> m_real;
    perf::Found m_found;
};

int main(int argc, char *argv[]) {
    std::function<bool(perf::Load &)> card;
#ifdef __linux__
    card = perf::listen();
#endif
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    perf::Recorder r([&](std::function<void()> changed) -> std::unique_ptr<perf::Machine> {
        if (args.size() > 3) return std::make_unique<Pinned>(std::move(changed), args[2].toLongLong(), args[3]);
        return perf::Machine::make(std::move(changed));
    }, card);
    QObject::connect(&r, &perf::Recorder::recording, [](const QString &file) { std::printf("%s\n", qPrintable(file)); std::fflush(stdout); });
    r.start();
    std::printf("recording to %s\n", qPrintable(perf::folder()));
    std::fflush(stdout);
    std::signal(SIGINT, [](int) { QCoreApplication::quit(); });
    if (args.size() > 1) QTimer::singleShot(args[1].toInt() * 1000, &app, &QCoreApplication::quit);
    return QCoreApplication::exec();
}
