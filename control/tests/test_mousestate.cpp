#include "mousestate.h"

#include <cstdio>

static int failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); ++failed; } } while (0)

using mousestate::State;

int main() {
    const qint64 t = 1'800'000'000;

    // the file's keys, both ways; what agent/mouse.py writes reads the same
    const State s = mousestate::parse(QJsonDocument::fromJson(R"({"link": "receiver", "battery": 64, "at": 1800000000})").object());
    CHECK(s.link == "receiver" && s.battery == 64 && s.at == t);
    CHECK(mousestate::parse(mousestate::json(s)).at == t && mousestate::parse(mousestate::json(s)) == s);
    CHECK(mousestate::parse({}).link == "none" && mousestate::parse({}).battery == -1);

    // written when something changed or every kRewrite
    CHECK(!mousestate::due({"receiver", 64, t}, {"receiver", 64, t + 60}));
    CHECK(mousestate::due({"receiver", 64, t}, {"receiver", 63, t + 60}));
    CHECK(mousestate::due({"receiver", 64, t}, {"asleep", -1, t + 10}));
    CHECK(mousestate::due({"receiver", 64, t}, {"receiver", 64, t + mousestate::kRewrite}));

    // known only fresh and from the mouse; low only on its battery
    CHECK(mousestate::known({"receiver", 64, t}, t + 60));
    CHECK(!mousestate::known({"receiver", 64, t}, t + mousestate::kStale));
    CHECK(!mousestate::known({"asleep", -1, t}, t));
    CHECK(mousestate::low({"receiver", 20, t}, t) && !mousestate::low({"receiver", 21, t}, t));
    CHECK(!mousestate::low({"cable", 5, t}, t));
    CHECK(mousestate::describe({"cable", 100, t}, t) == "charging");          // the cable always says 100 %
    CHECK(mousestate::describe({"receiver", 40, t}, t) == "40%");
    CHECK(mousestate::describe({"asleep", -1, t}, t) == "asleep");
    CHECK(mousestate::describe({"none", -1, t}, t) == "not plugged in");
    CHECK(mousestate::describe({"receiver", 40, t}, t + mousestate::kStale) == "not read lately");

    // the cable went in or out: nothing else is believed until the mouse answers the new way
    using mousestate::Wait;
    CHECK(mousestate::expected(Wait::Nothing, {"asleep", -1, t}));
    CHECK(mousestate::expected(Wait::Cable, {"cable", 100, t}) && !mousestate::expected(Wait::Cable, {"receiver", 64, t}));
    CHECK(mousestate::expected(Wait::Receiver, {"receiver", 64, t}) && !mousestate::expected(Wait::Receiver, {"asleep", -1, t}));
    CHECK(!mousestate::expected(Wait::Receiver, {"receiver", -1, t}));
    CHECK(mousestate::expected(Wait::Awake, {"cable", 100, t}) && !mousestate::expected(Wait::Awake, {"asleep", -1, t}));
    CHECK(!mousestate::known({"receiver", -1, t}, t));          // what is written the moment the cable leaves

    // one discharge: 20 % once, 10 % once, nothing again until charged
    int say = 0, w = 0;
    w = mousestate::warn(w, {"receiver", 50, t}, t, &say);
    CHECK(w == 0 && say == 0);
    w = mousestate::warn(w, {"receiver", 19, t}, t, &say);
    CHECK(w == 20 && say == 20);
    w = mousestate::warn(w, {"receiver", 15, t}, t, &say);
    CHECK(w == 20 && say == 0);
    w = mousestate::warn(w, {"receiver", 21, t}, t, &say);          // a reading a little higher: still this discharge
    CHECK(w == 20 && say == 0);
    w = mousestate::warn(w, {"receiver", 20, t}, t, &say);
    CHECK(w == 20 && say == 0);
    w = mousestate::warn(w, {"asleep", -1, t}, t, &say);           // nothing learned
    CHECK(w == 20 && say == 0);
    w = mousestate::warn(w, {"receiver", 8, t}, t, &say);
    CHECK(w == 10 && say == 10);
    w = mousestate::warn(w, {"receiver", 6, t}, t, &say);
    CHECK(w == 10 && say == 0);
    w = mousestate::warn(w, {"cable", 6, t}, t, &say);             // plugged in: the next discharge warns again
    CHECK(w == 0 && say == 0);
    w = mousestate::warn(0, {"receiver", 9, t}, t, &say);          // found already under 10 %: only that one
    CHECK(w == 10 && say == 10);
    w = mousestate::warn(10, {"receiver", 35, t}, t, &say);        // charged elsewhere (the other system)
    CHECK(w == 0 && say == 0);
    CHECK(mousestate::warning({"receiver", 18, t}) == "Scimitar battery at 18%: plug its cable in.");

    if (failed) std::printf("%d failed\n", failed);
    return failed ? 1 : 0;
}
