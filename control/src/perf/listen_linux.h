// The recorder's ear to barch-sensors, for barch-lightsd and barch-perf. The connection is made in the recorder's own thread
#pragma once
#include "feed.h"
#include "shared.h"

#include <functional>

namespace perf {

inline std::function<bool(Load &)> listen() {
    return [live = std::shared_ptr<monitor::Live>()](Load &l) mutable {
        if (!live) live = std::make_shared<monitor::Live>("the games' recorder", "basic", 1000);
        const auto o = live->now();
        return o && machineFrom(*o, l);
    };
}

}  // namespace perf
