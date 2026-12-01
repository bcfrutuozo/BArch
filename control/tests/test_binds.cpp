// The bound keys: what is understood, and what a press plays, in time.
#include "binds.h"

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

static int failures = 0;
#define CHECK(x) \
    do { if (!(x)) { failures++; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

using namespace binds;

struct Fake : Sink {
    std::string out;
    void key(int k, bool down) override { out += std::string(down ? "+" : "-") + keynames::all()[static_cast<size_t>(k)].name + " "; }
    void text(const std::string &t) override { out += "'" + t + "' "; }
    void open(const std::string &t, const std::string &a) override { out += "open(" + t + "," + a + ") "; }
    std::string take() { return std::exchange(out, {}); }
};

static std::shared_ptr<Action> keys(const char *s) {
    auto a = std::make_shared<Action>();
    a->kind = Action::Kind::Keys;
    a->keys = parseKeys(s).value();
    return a;
}

static std::shared_ptr<Action> macro(const char *s, bool repeat = false) {
    auto a = std::make_shared<Action>();
    a->kind = Action::Kind::Macro;
    a->steps = parseMacro(s).value();
    a->repeat = repeat;
    return a;
}

int main() {
    const Time t0{};
    const auto at = [t0](int ms) { return t0 + Ms(ms); };

    {   // names: every one found again, and its position when it has one
        const auto all = keynames::all();
        for (size_t i = 0; i < all.size(); i++) {
            CHECK(keynames::find(all[i].name) == static_cast<int>(i));
            if (all[i].kind == keynames::Kind::Board) CHECK(keynames::fromScan(all[i].scan) == static_cast<int>(i));
            if (all[i].kind == keynames::Kind::Media) CHECK(all[i].vk != 0);
        }
        CHECK(keynames::find("CTRL") == keynames::find("lctrl") && keynames::find("") == -1 && keynames::fromScan(0) == -1);
        CHECK(keynames::modifier(keynames::find("rwin")) && !keynames::modifier(keynames::find("a")) && !keynames::modifier(-1));
    }
    {   // shortcuts
        CHECK(parseKeys("t+shift+ctrl") == std::vector<int>({keynames::find("lshift"), keynames::find("lctrl"), keynames::find("t")}));
        CHECK(parseKeys("ctrl+ctrl+a")->size() == 2);
        for (const char *bad : {"", "ctrl+", "+a", "ctrl++a", "nokey", "ctrl a"}) {
            std::string e;
            CHECK(!parseKeys(bad, &e) && !e.empty());
        }
    }
    {   // macros
        CHECK(parseMacro("a 100ms b")->size() == 9 && parseMacro("+a -a")->size() == 2);
        CHECK(parseMacro("+minus  -minus\n1")->size() == 6);
        for (const char *bad : {"", "  ", "+", "-", "100", "ms", "99999999999ms", "60001ms", "a, b", "+nokey"}) {
            std::string e;
            CHECK(!parseMacro(bad, &e) && !e.empty());
        }
    }
    {   // a shortcut is held while the button is, and repeats its key
        Fake f;
        Player p(f);
        p.press(1, keys("ctrl+a"), at(0));
        CHECK(f.take() == "+lctrl +a ");
        CHECK(p.due() == at(400));
        p.tick(at(399));
        CHECK(f.take().empty());
        p.tick(at(400));
        CHECK(f.take() == "+a " && p.due() == at(433));
        p.release(1, at(410));
        CHECK(f.take() == "-a -lctrl " && !p.due());
        p.release(1, at(420));
        CHECK(f.take().empty());
    }
    {   // a modifier or a click does not repeat: nothing to wait for
        Fake f;
        Player p(f);
        p.press(1, keys("lshift"), at(0));
        p.press(2, keys("mouse1"), at(0));
        CHECK(!p.due());
    }
    {   // two buttons with the same modifier: it goes up with the second
        Fake f;
        Player p(f);
        p.press(1, keys("shift+a"), at(0));
        p.press(2, keys("shift+b"), at(10));
        CHECK(f.take() == "+lshift +a +b ");
        p.release(1, at(20));
        CHECK(f.take() == "-a " && p.due() == at(410));          // the last pressed still repeats
        p.release(2, at(30));
        CHECK(f.take() == "-b -lshift ");
    }
    {   // a macro plays to its end in its own time, once while held
        Fake f;
        Player p(f);
        p.press(1, macro("ctrl+c 100ms v"), at(0));
        CHECK(f.take() == "+lctrl +c " && p.due() == at(25));
        p.release(1, at(5));
        CHECK(f.take().empty());
        p.tick(at(25));
        CHECK(f.take() == "-c -lctrl ");
        p.tick(at(149));
        CHECK(f.take().empty());
        p.tick(at(150));
        CHECK(f.take() == "+v ");
        p.tick(at(500));
        CHECK(f.take() == "-v " && !p.due());
        p.press(1, macro("a"), at(600));
        p.tick(at(1000));
        CHECK(f.take() == "+a -a " && !p.due());          // held: not again
        p.release(1, at(1100));
        p.press(1, macro("a"), at(1200));
        CHECK(f.take() == "+a ");
    }
    {   // what a macro leaves pressed is let go
        Fake f;
        Player p(f);
        p.press(1, macro("+w +shift 50ms"), at(0));
        p.tick(at(50));
        CHECK(f.take() == "+w +lshift -lshift -w ");
    }
    {   // repeated while held, with time in the loop even when it has none
        Fake f;
        Player p(f);
        p.press(1, macro("+a -a", true), at(0));
        CHECK(f.take() == "+a -a " && p.due() == at(25));
        p.tick(at(25));
        CHECK(f.take() == "+a -a ");
        p.tick(at(10000));
        CHECK(f.take() == "+a -a ");          // late: not all it missed
        p.release(1, at(10001));
        p.tick(at(20000));
        f.take();          // at most the round it was in
        p.tick(at(30000));
        CHECK(f.take().empty() && !p.due());
    }
    {   // pressed again while it still plays: not twice
        Fake f;
        Player p(f);
        p.press(1, macro("a 1000ms b"), at(0));
        p.release(1, at(10));
        p.press(1, macro("a 1000ms b"), at(100));
        p.tick(at(3000));
        CHECK(f.take() == "+a -a +b -b ");
    }
    {   // text and programs, once; a button without an action
        Fake f;
        Player p(f);
        auto t = std::make_shared<Action>();
        t->kind = Action::Kind::Text;
        t->text = "hi";
        p.press(1, t, at(0));
        p.release(1, at(1));
        auto o = std::make_shared<Action>();
        o->kind = Action::Kind::Open;
        o->text = "x.exe";
        p.press(1, o, at(2));
        p.press(2, nullptr, at(3));
        p.press(3, std::make_shared<Action>(), at(3));
        CHECK(f.take() == "'hi' open(x.exe,) " && !p.due());
    }
    {   // everything let go
        Fake f;
        Player p(f);
        p.press(1, keys("ctrl+a"), at(0));
        p.press(2, macro("+b 100ms"), at(0));
        f.take();
        p.clear();
        CHECK(f.take() == "-a -lctrl -b " && !p.due());
    }
    std::printf("%s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
