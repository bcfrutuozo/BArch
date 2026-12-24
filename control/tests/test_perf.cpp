#include "session.h"

#include <cstdio>
#include <string>

static int failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); ++failed; } } while (0)

static bool has(const std::string &s, const char *part) { return s.find(part) != std::string::npos; }

int main() {
    using perf::Session;
    CHECK(Session::number(1.25, 1) == "1.3" && Session::number(12, 2) == "12" && Session::number(0.05, 2) == "0.05" && Session::number(-1.5, 1) == "-1.5" && Session::number(2.999, 2) == "3");
    CHECK(perf::binOf(0.1) == 0 && perf::binOf(0.5) == 0);
    const double mid = perf::kFirstBin * std::pow(perf::kBinRatio, perf::binOf(6.94) + 0.5);
    CHECK(std::abs(mid / 6.94 - 1) < 0.006);

    // 100 frames a second for 5 seconds, one of 60 ms in the third, the game behind another window in the fifth
    Session s;
    double at = 0;
    while (at < 5) {
        s.frame(at);
        at += at >= 2.495 && at < 2.505 ? 0.06 : 0.01;
    }
    for (int i = 0; i < 5; i++) s.load(i, {1.5, 20, 90, 7000, 80, 2900, 400, 60, 9000, i < 4});
    CHECK(s.take(0).empty());
    const std::string line = s.take(4);
    CHECK(has(line, "{\"at\":[0,1,2,3]") && has(line, "\"hitched\":1,\"hitches\":[[2,60]]"));
    CHECK(has(line, "\"cpu\":[1.5,1.5,1.5,1.5]") && has(line, "\"front\":[1,1,1,1]") && has(line, "\"watts\":[400,"));
    const std::string behind = s.take(5);
    CHECK(has(behind, "{\"at\":[4]") && has(behind, "\"frames\":0,") && has(behind, "\"front\":[0]") && !has(behind, "\"fps\":[0]"));
    CHECK(s.take(100).empty());

    // a loading screen is a second without frames, not a frame of three seconds; what is not known is left out
    Session l;
    l.frame(0.1);
    l.frame(0.2);
    l.frame(3.2);
    for (int i = 0; i < 4; i++) {
        perf::Load load;
        load.all = 10;
        l.load(i, load);
    }
    const std::string loading = l.take(4);
    CHECK(has(loading, "\"frames\":1,") && has(loading, "\"hitched\":0") && has(loading, "\"fps\":[1,0,0,1]") && !has(loading, "\"gpu\""));

    // frames of seconds nobody measured (asleep) are not a row
    Session n;
    n.frame(1);
    n.frame(1.01);
    CHECK(n.take(10).empty());

    if (!failed) std::printf("ok\n");
    return failed;
}
