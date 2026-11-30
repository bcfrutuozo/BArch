#include "minute.h"
#include "psu.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <set>

static int failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); ++failed; } } while (0)

int main() {
    report::Minute m;
    m.add({{"a", 10}, {"b", 1}});
    m.add({{"a", 30}, {"b", std::numeric_limits<double>::quiet_NaN()}});
    m.add({{"a", 20}});
    CHECK(m.values["a"].avg() == 20 && m.values["a"].min == 10 && m.values["a"].max == 30 && m.values["a"].n == 3);
    CHECK(m.values["b"].n == 1 && m.values["b"].avg() == 1);

    // the collector refuses an average outside its minimum and maximum
    report::Value v;
    for (int i = 0; i < 12; i++) v.add(0.1);
    CHECK(v.min <= v.avg() && v.avg() <= v.max);
    report::Value below;
    below.add(-3);
    below.add(-1);
    CHECK(below.min == -3 && below.max == -1);

    CHECK(report::minuteOf(1800000059) == 1800000000);
    CHECK(report::minuteOf(1800000060) == 1800000060);

    CHECK(report::hostName("DSK01") == "dsk01");
    CHECK(report::hostName("my_pc.lan.example.com") == "my-pc");
    CHECK(report::hostName("-x") == "x");
    CHECK(report::hostName("") == "pc");
    CHECK(report::hostName("NAS") == "pc");
    CHECK(report::hostName(std::string(50, 'a')).size() == 32);

    // the names of agent/psu.py metrics()
    psu::Snapshot s;
    s.outW = 300;
    s.connectors[0].n = 1;
    s.connectors[1].n = 2;
    s.connectors[1].inUse = true;
    s.connectors[1].pins = {1, 2, 3, 4, 5, 6};
    std::set<std::string> names;
    for (const auto &[k, x] : psu::metrics(s)) names.insert(k);
    const std::set<std::string> want{"psu.out_w", "psu.eff", "psu.temp", "psu.fan", "psu.12v.v", "psu.12v.a", "psu.5v.v", "psu.5v.a", "psu.3v3.v", "psu.3v3.a",
                                     "psu.c2.max", "psu.c2.spread", "psu.c2.avg", "psu.c2.watts", "psu.c2.p1", "psu.c2.p2", "psu.c2.p3", "psu.c2.p4", "psu.c2.p5", "psu.c2.p6"};
    CHECK(names == want);
    s.inW = 320;
    CHECK(psu::metrics(s).size() == want.size() + 1);
    return failed ? 1 : 0;
}
