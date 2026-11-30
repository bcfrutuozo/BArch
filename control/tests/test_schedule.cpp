#include "schedule.h"

#include <cstdio>

static int failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); ++failed; } } while (0)

int main() {
    CHECK(!schedule::light(7));
    CHECK(schedule::light(8));
    CHECK(schedule::light(17));
    CHECK(!schedule::light(18));
    CHECK(!schedule::light(0));
    CHECK(schedule::untilChange(17, 59, 59) == 1000u);
    CHECK(schedule::untilChange(7, 59, 0) == 60000u);
    CHECK(schedule::untilChange(8, 0, 0) == 10u * 3600 * 1000);
    CHECK(schedule::untilChange(18, 0, 0) == 14u * 3600 * 1000);
    CHECK(schedule::untilChange(23, 0, 0) == 9u * 3600 * 1000);
    CHECK(schedule::untilChange(0, 0, 0) == 8u * 3600 * 1000);
    return failed ? 1 : 0;
}
