#include "notices.h"

#include <cstdio>

using namespace notices;

static int failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); ++failed; } } while (0)

static Event ev(int64_t ts, const char *name, std::map<std::string, std::string> data = {}) { return {ts, "fw", name, std::move(data)}; }

int main() {
    // the first look learns and says nothing
    Seen s;
    CHECK(s.take({ev(10, "a"), ev(20, "b")}).empty());
    CHECK(s.known && s.ts == 20);
    // the same answer again
    CHECK(s.take({ev(20, "b"), ev(10, "a")}).empty());
    // newer ones, oldest first, whatever the order they come in
    auto f = s.take({ev(40, "d"), ev(30, "c"), ev(20, "b")});
    CHECK(f.size() == 2 && f[0].name == "c" && f[1].name == "d");
    // another source in the very same second, read later
    f = s.take({ev(40, "e"), ev(40, "d")});
    CHECK(f.size() == 1 && f[0].name == "e");
    CHECK(s.take({ev(40, "d"), ev(40, "e")}).empty());
    // the same event of two sites in one second is two events
    f = s.take({ev(50, "fw.down", {{"site", "a"}}), ev(50, "fw.down", {{"site", "b"}})});
    CHECK(f.size() == 2);
    // nothing there at first: whatever comes is new
    Seen empty;
    CHECK(empty.take({}).empty() && empty.known);
    CHECK(empty.take({ev(5, "a")}).size() == 1);

    Outage o;
    CHECK(!o.missed() && !o.missed() && o.missed());
    CHECK(!o.missed());
    CHECK(o.answered());
    CHECK(!o.answered());
    CHECK(!o.missed() && !o.missed());
    CHECK(!o.answered());          // two misses were never said
    CHECK(!o.missed());

    CHECK(notice(ev(1, "fw.down", {{"site", "a"}, {"error", "timed out"}})) == (Notice{"Firewall a is not answering", "timed out"}));
    CHECK(notice(ev(1, "fw.ipsec", {{"site", "a"}, {"name", "con1"}, {"up", "no"}})).title == "Firewall a: tunnel down");
    CHECK(notice(ev(1, "fw.ipsec", {{"site", "a"}, {"name", "con1"}, {"up", "yes"}})).title == "Firewall a: tunnel is back");
    CHECK(notice(ev(1, "fw.client", {{"site", "a"}, {"if", "IOT"}, {"hostname", "sem nome"}, {"ip", "1"}, {"mac", "2"}})) == (Notice{"New device on IOT (a)", "no name, 1, 2"}));
    CHECK(notice(ev(1, "cert.expiring", {{"hosts", "h"}, {"count", "1"}, {"days", "8"}})).body == "h (8 days left)");
    CHECK(notice(ev(1, "nas.array", {{"state", "STOPPED"}, {"previous", "STARTED"}})) == (Notice{"NAS array: STOPPED", "It was STARTED."}));
    CHECK(notice(ev(1, "later.kind", {{"text", "t"}})) == (Notice{"later.kind", "t"}));

    CHECK(notify({}).empty());
    CHECK(notify({ev(1, "nas.up"), ev(2, "nas.up")}).size() == 2);
    const auto burst = notify(std::vector<Event>(9, ev(1, "nas.up")));
    CHECK(burst.size() == 1 && burst[0].title == "9 new events");
    return failed ? 1 : 0;
}
