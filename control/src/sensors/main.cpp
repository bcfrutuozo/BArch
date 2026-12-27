// barch-sensors: the one that reads the machine's sensors, for the bar, the Monitor, BArch Control, the board's screen, the games'
// recorder and the history alike (docs/monitor.md). barch-sensors.service runs it.
//   barch-sensors                          the service
//   barch-sensors --who                    who is listening, and what it cost so far (JSON)
//   barch-sensors --follow <want> [ms]     what it tells, a JSON a line: all, basic, card, psu
#include "hub.h"

#include <QCoreApplication>
#include <QJsonDocument>

#include <csignal>
#include <cstdio>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const QStringList a = app.arguments().mid(1);
    if (!a.isEmpty()) {
        const bool who = a[0] == "--who";
        if (!who && (a[0] != "--follow" || a.size() < 2)) { std::fputs("barch-sensors [--who | --follow all|basic|card|psu [milliseconds]]\n", stderr); return 2; }
        QLocalSocket s;
        s.connectToServer(monitor::sensorsSocket());
        if (!s.waitForConnected(1500)) { std::fputs("barch-sensors.service is not running\n", stderr); return 3; }
        s.write(QJsonDocument(QJsonObject{{"as", a.value(3, "a terminal")}, {"want", who ? "who" : a[1]}, {"every", a.value(2, "1000").toInt()}}).toJson(QJsonDocument::Compact) + '\n');
        while (s.waitForReadyRead(who ? 3000 : -1) || s.canReadLine()) while (s.canReadLine()) {
            if (std::fputs(s.readLine().constData(), stdout) < 0 || std::fflush(stdout) != 0) return 0;
            if (who) return 0;
        }
        return who ? 1 : 0;          // the service went away: whoever reads this starts it again
    }
    monitor::Hub hub;
    if (!hub.listen()) { std::fputs("another barch-sensors is already running, or its socket could not be made\n", stderr); return 1; }
    for (const int sig : {SIGTERM, SIGINT}) std::signal(sig, [](int) { std::_Exit(0); });          // it holds nothing that has to be put away
    return app.exec();
}
