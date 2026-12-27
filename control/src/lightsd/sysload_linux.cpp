// Linux: what barch-sensors tells everyone (src/sensors), asked while the board's screen shows it.
#include "sysload.h"

#include "feed.h"

#include <algorithm>
#include <cmath>

SysLoad::SysLoad() : m_live(std::make_shared<monitor::Live>("the board's screen", "basic", 1000)) {}
SysLoad::~SysLoad() = default;

dashboard::Usage SysLoad::sample() {
    dashboard::Usage u;
    const auto o = m_live->now(700);          // it waits only at the first time
    if (!o) return u;
    const auto whole = [](double v) { return std::clamp(static_cast<int>(std::lround(v)), 0, 100); };
    u.cpu = whole((*o)["cpu"].toDouble());
    u.gpu = whole((*o)["gpu"].toDouble());
    if (const double all = (*o)["mem_all"].toDouble(); all > 0) u.ram = whole((*o)["mem"].toDouble() * 100 / all);
    return u;
}
