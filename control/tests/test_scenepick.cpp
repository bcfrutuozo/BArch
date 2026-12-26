#include "scenepick.h"

#include <cstdio>
#include <fstream>
#include <iterator>

static int failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); ++failed; } } while (0)

int main(int argc, char **argv) {
    using namespace scenepick;
    const Catalog c = parse(R"({"minutes": 30, "scenes": [
      {"id": "n1", "label": "By \"night\" {", "side": "dark"}, {"id": "n2", "side": "dark"},
      {"id": "d1", "side": "light"}, {"id": "d2", "side": "light"}, {"id": "d3", "side": "light"}, {"id": "nowhere"}]})");
    CHECK(c.minutes == 30 && c.scenes.size() == 5);
    // in turn, half an hour each, and the other mode has one of its own at once
    CHECK(scene(c, "", "desktop", true, 0) == "n1");
    CHECK(scene(c, "", "desktop", true, 1799) == "n1");
    CHECK(scene(c, "", "desktop", true, 1800) == "n2");
    CHECK(scene(c, "", "desktop", true, 3600) == "n1");
    CHECK(scene(c, "", "desktop", false, 3600) == "d3");
    // a photo kept in one mode, the other one in turn; the lock screen apart
    const std::string w = R"({"desktop": {"dark": "n2", "light": "rotate"}, "lock": {"dark": "rotate", "light": "d1"}})";
    CHECK(scene(c, w, "desktop", true, 0) == "n2" && scene(c, w, "desktop", true, 3600) == "n2");
    CHECK(scene(c, w, "desktop", false, 1800) == "d2");
    CHECK(scene(c, w, "lock", true, 0) == "n1" && scene(c, w, "lock", false, 3600) == "d1");
    // a photo of the other mode, one that is gone, the file of before: in turn
    CHECK(scene(c, R"({"desktop": {"dark": "d1"}})", "desktop", true, 0) == "n1");
    CHECK(scene(c, R"({"desktop": "mountains", "lock": "mountains"})", "desktop", true, 1800) == "n2");
    CHECK(scene(parse(""), w, "desktop", true, 0).empty());
    CHECK(untilNext(c, 0) == 1800000u && untilNext(c, 1799) == 1000u);

    // out of the rotation: skipped in turn, still there to be chosen; with all of them out, all take turns
    const Catalog o = parse(R"({"minutes": 30, "scenes": [{"id": "a", "side": "dark", "mine": true, "turn": false}, {"id": "b", "side": "dark"},
      {"id": "c", "side": "dark", "turn": true}, {"id": "d", "side": "light", "turn": false}, {"id": "e", "side": "light", "turn": false}]})");
    CHECK(scene(o, "", "desktop", true, 0) == "b" && scene(o, "", "desktop", true, 1800) == "c" && scene(o, "", "desktop", true, 3600) == "b");
    CHECK(scene(o, R"({"desktop": {"dark": "a"}})", "desktop", true, 0) == "a");
    CHECK(scene(o, "", "desktop", false, 0) == "d" && scene(o, "", "desktop", false, 1800) == "e");

    if (argc > 1) {                                             // the repo's catalog: five of each
        std::ifstream f(argv[1], std::ios::binary);
        const Catalog real = parse(std::string(std::istreambuf_iterator<char>(f), {}));
        int night = 0;
        for (const auto &s : real.scenes) night += s.second == "dark";
        CHECK(real.minutes == 30 && real.scenes.size() == 10 && night == 5);
    }
    return failed ? 1 : 0;
}
