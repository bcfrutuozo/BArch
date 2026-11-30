// barch-psu: one reading of the power supply in the terminal (what `barch psu status` prints). Read only.
#include "psu.h"

#include <cstdio>

int main() {
    try {
        const auto s = psu::summarize(psu::read(true));
        std::puts(psu::text(s).c_str());
        return s.problems.empty() ? 0 : 1;
    } catch (const std::exception &e) {
        std::fprintf(stderr, "psu: %s\n", e.what());
        return 1;
    }
}
