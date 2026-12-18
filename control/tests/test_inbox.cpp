#include "inbox.h"

#include <QJsonDocument>
#include <cstdio>

static int failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); ++failed; } } while (0)

static QJsonObject json(const char *s) { return QJsonDocument::fromJson(s).object(); }

int main() {
    bool ok = false;
    CHECK(inbox::reviewCount(json(R"({"ok": true, "counts": {"review": 19, "done": 1080}})"), &ok) == 19 && ok);
    CHECK(inbox::reviewCount(json(R"({"ok": true, "counts": {"done": 3}})"), &ok) == 0 && ok);
    CHECK(inbox::reviewCount(json(R"({"ok": false, "error": "bad token"})"), &ok) == 0 && !ok);
    CHECK(inbox::reviewCount(QJsonObject{}, &ok) == 0 && !ok);          // not JSON at all
    CHECK(inbox::decideCount(json(R"({"ok": true, "decide": [{}, {}, {}]})"), &ok) == 3 && ok);
    CHECK(inbox::decideCount(json(R"({"ok": true})"), &ok) == 0 && !ok);

    auto s = inbox::sources();
    CHECK(s.size() == 3 && s[0].page == "music/review" && s[2].page == "video/dub");
    CHECK(inbox::firstPage(s) == "music/review");          // nothing: the review queue
    s[2].ok = true; s[2].count = 5;
    s[0].ok = true;
    CHECK(inbox::total(s) == 5 && inbox::firstPage(s) == "video/dub");

    const QString t = inbox::tooltip(s, true);
    CHECK(t.contains("Video dub 5") && !t.contains("Music review") && t.contains("Music library: no answer"));
    CHECK(inbox::tooltip(s, false).contains("not answering"));
    s[2].count = 0;
    CHECK(inbox::tooltip(s, true).contains("nothing waits"));

    // what grew: only between two answers of the same source
    auto before = inbox::sources(), now = inbox::sources();
    before[0].ok = now[0].ok = true; before[0].count = 19; now[0].count = 22;
    before[2].ok = now[2].ok = true; before[2].count = 5; now[2].count = 3;          // fewer: nothing to say
    now[1].ok = true; now[1].count = 4;                                                 // did not answer before
    const QStringList g = inbox::grown(before, now);
    CHECK(g.size() == 1 && g[0] == "3 new album(s) to review (22 in all)");
    CHECK(inbox::grown({}, now).isEmpty());                                              // the first answer

    if (failed) std::printf("%d failed\n", failed);
    return failed ? 1 : 0;
}
