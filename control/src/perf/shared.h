// The machine's side of a second, from what barch-sensors tells everyone (src/sensors): the recorder only keeps it. Pure
#pragma once
#include "session.h"

#include <QJsonObject>

namespace perf {

inline bool machineFrom(const QJsonObject &o, Load &l) {          // false: nothing about the graphics card in it
    l.all = o["cpu"].toDouble(-1);
    l.core = o["cpu_top"].toDouble(-1);
    if (!o.contains("gpu")) return false;
    l.gpu = o["gpu"].toDouble();
    l.mhz = o["gpu_clock"].toDouble(-1);
    l.watts = o["gpu_watts"].toDouble(-1);
    l.temp = o["gpu_temp"].toDouble(-1);
    l.vram = o.contains("vram") ? o["vram"].toDouble() / 1048576 : -1;
    return true;
}

}  // namespace perf
