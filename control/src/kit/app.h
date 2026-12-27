// The main() every small program of BArch shares: one window per program, --grab for a picture, what it remembers.
#pragma once
#include <QStringList>

#include <functional>

class QQmlApplicationEngine;

namespace kit {

struct App {
    const char *id;          // barch-view: the program, its window's class and its state file (without barch-)
    const char *name;        // BArch View
    const char *uri;         // BArch.View, whose Main.qml has `property string where` and `function summon(where)`
    const char *where;       // what the argument is, for --help
    bool file = true;        // the argument is a path: made absolute, for the window already open is elsewhere
    std::function<void(QQmlApplicationEngine &)> ready = {};          // before the window: image providers
    // a start that is not a window: returns the exit code, or -1 to go on
    std::function<int(const QStringList &)> command = {};
};
int run(int argc, char *argv[], const App &app);

}  // namespace kit
