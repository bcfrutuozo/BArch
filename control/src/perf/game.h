// What the recorder needs to know of the system it runs on: which game is in front, when it hands over a frame, and how
// much of the machine it takes. game_win.cpp and game_linux.cpp; recorder.cpp is the same on both.
#pragma once
#include "session.h"

#include <QJsonObject>
#include <QString>

#include <functional>
#include <memory>
#include <vector>

namespace perf {

struct Found {
    qint64 pid = 0;
    QString exe;           // "wow.exe", lower case, the same on both systems
    QString path;
    bool operator==(const Found &o) const { return pid == o.pid; }
};

// a game that is open, being measured
class Game {
public:
    virtual ~Game() = default;
    virtual bool alive() = 0;
    // when it handed over its frames since the last call, in seconds since `began`
    virtual std::vector<double> frames() = 0;
    // the game's and the processor's use since the last call
    virtual void read(Load &l) = 0;
    // its version, the screen and the window; asked once it has settled
    virtual QJsonObject about() = 0;
};

class Machine {
public:
    virtual ~Machine() = default;
    virtual Found front() = 0;                                   // the program in front when it is a game, pid 0 otherwise
    virtual std::unique_ptr<Game> open(const Found &f) = 0;      // null: its frames cannot be read
    virtual QJsonObject about() = 0;                             // system, kernel or build
    // calls back when another program comes to the front, so nothing has to look for one; from the thread that made it
    static std::unique_ptr<Machine> make(std::function<void()> changed);
};

}  // namespace perf
