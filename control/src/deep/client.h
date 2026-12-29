// The Monitor's side of deep.h: nothing when barch-lightsd is not running, or is not elevated
#pragma once
#include "deep.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <memory>
#include <optional>
#include <vector>

namespace deep {

inline DWORD ask(char what, void *to, size_t size) {
    DWORD n = 0;
    return CallNamedPipeW(kPipe, &what, 1, to, static_cast<DWORD>(size), &n, 150) ? n : 0;
}
inline std::optional<Heat> heat() {
    Heat h;
    return ask(kHeat, &h, sizeof h) == sizeof h && h.version == 1 ? std::optional(h) : std::nullopt;
}
inline std::unique_ptr<Memory> memory() {          // a second and a half the first time: the bus is slow
    auto m = std::make_unique<Memory>();
    return ask(kMemory, m.get(), sizeof *m) == sizeof *m && m->version == 1 ? std::move(m) : nullptr;
}
inline std::vector<Traffic> traffic() {
    std::vector<Traffic> l(kMost);
    l.resize(ask(kTraffic, l.data(), l.size() * sizeof(Traffic)) / sizeof(Traffic));
    return l;
}

}  // namespace deep
