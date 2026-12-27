// BArch Notes (src/notes): what a text says, the editor's small edits, and a folder of notes with somebody else writing in it.
#include "text.h"
#include "vault.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>

#include <cstdio>
#include <functional>

using namespace notes;
static int failed = 0;
static void check(const char *what, bool ok) { if (!ok) { std::printf("%s\n", what); ++failed; } }
static void same(const char *what, const QString &got, const QString &want) { if (got != want) { std::printf("%s: \"%s\", not \"%s\"\n", what, qPrintable(got), qPrintable(want)); ++failed; } }
static bool until(const std::function<bool()> &f) { QElapsedTimer t; t.start(); while (!f() && t.elapsed() < 6000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20); return f(); }
static void put(const QString &path, const QByteArray &s) { QDir().mkpath(QFileInfo(path).path()); QFile f(path); if (f.open(QIODevice::WriteOnly)) f.write(s); }
static QString get(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : "(none)"; }
// "a|b": the cursor; after an edit, the same
static QString after(const QString &marked, const std::function<Edit(const QString &, int)> &f) {
    QString t = marked;
    const int at = int(t.indexOf('|'));
    t.remove('|');
    const Edit e = f(t, at);
    if (!e.any) return "none";
    t.replace(e.from, e.to - e.from, e.with);
    return t.insert(e.cursor, '|');
}

int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    same("title", titleOf("\n## The **big** plan\ntext", "f"), "The big plan");
    same("no title", titleOf("  \n", "file"), "file");
    same("name", fileFor("a/b: \"c\"?  #x."), "a b c x");
    same("Windows' own", fileFor("CON"), "CON note");
    same("nothing", fileFor("///"), "New note");
    same("excerpt", excerpt("# T\n\n- [ ] one\n- two", ""), "one  two");
    same("excerpt of the search", excerpt("# T\nx\nO pão de açúcar", "acucar"), "O pão de açúcar");
    same("tags", tagsOf("#casa e #Saúde a#b `#no` # x\n```\n#code\n```\nhttp://x/#y #casa").join(','), "casa,saúde");
    same("links", linksOf("[[One]] [[Two|2]] `[[no]]`").join(','), "One,Two");
    same("relinked", relink("[[One]] [[one|1]] [[Onety]]", "One", "Uno"), "[[Uno]] [[Uno|1]] [[Onety]]");
    check("tasks", tasksOf("- [ ] a\n- [x] b\n  - [X] c\n[ ] d").all == 3 && tasksOf("- [x] b").done == 1);
    check("found", found("pao de acucar", "Açúcar pão") && !found("pao", "pao x"));

    same("a list goes on", after("- one|", enter), "- one\n- |");
    same("in the middle", after("- on|e", enter), "- on\n- |e");
    same("tasks go on empty", after("  - [x] a|", enter), "  - [x] a\n  - [ ] |");
    same("numbers count", after("9. a|", enter), "9. a\n10. |");
    same("an empty one ends it", after("- a\n- |", enter), "- a\n|");
    same("plain", after("abc|", enter), "none");
    const auto in = [](const QString &t, int at) { return indent(t, at, at, false); };
    const auto out = [](const QString &t, int at) { return indent(t, at, at, true); };
    same("in", after("- a|", in), "    - a|");
    same("out", after("    - a|", out), "- a|");
    same("a tab in a text", after("ab|c", in), "ab    |c");
    same("ticked", after("- [ ] a|b", tick), "- [x] a|b");
    same("not ticked", after("- [x] a|b", tick), "- [ ] a|b");
    same("made a task", after("- a|b", tick), "- [ ] a|b");
    same("a line made a task", after("|ab", tick), "- [ ] |ab");
    const auto bold = [](const QString &t, int) { return wrap(t, 1, 2, "**"); };
    same("bold", after("|abc", bold), "a**|b**c");
    const Edit e = wrap("a**b**c", 3, 4, "**");
    check("not bold", e.any && e.from == 1 && e.to == 6 && e.with == "b" && e.cursor == 1 && e.end == 2);
    same("heading", after("a|b", heading), "# a|b");
    same("no heading", after("### a|b", heading), "a|b");

    // ---- a folder
    QTemporaryDir dir;
    const QString root = dir.filePath("Notes");
    put(root + "/One.md", "# One\nsee [[Two]] #casa");
    put(root + "/sub/Two.md", "# Two\npão");
    put(root + "/.hidden/x.md", "# No");
    put(dir.filePath("Quick Notes.md"), "quick");
    Vault v;
    QString path, text;
    int openings = 0;
    QStringList told;
    QObject::connect(&v, &Vault::opened, [&](const QString &p, const QString &t) { path = p; text = t; ++openings; });
    QObject::connect(&v, &Vault::told, [&](const QString &t, bool) { told << t; });
    QObject::connect(&v, &Vault::renamed, [&](const QString &, const QString &to) { path = to; });
    v.setProperty("extra", dir.filePath("Quick Notes.md"));
    v.setFolder(root);
    check("three notes", until([&] { return v.ready() && v.count() == 3; }) && v.list().first().toMap()["title"] == "Quick Notes");
    v.setQuery("pao");
    check("searched", v.list().size() == 1 && v.list()[0].toMap()["folder"] == "sub");
    v.setQuery("");
    v.setTag("casa");
    check("by tag", v.list().size() == 1 && v.tags().size() == 1);
    v.setTag("");
    check("linked", v.linkedFrom(root + "/sub/Two.md").size() == 1 && v.byTitle("two") == root + "/sub/Two.md");

    v.open(root + "/One.md");
    check("opened", until([&] { return openings == 1; }) && text.startsWith("# One"));
    v.write(root + "/One.md", "# One\nmine");
    v.finish();
    same("written", get(root + "/One.md"), "# One\nmine");
    put(root + "/One.md", "# One\nfrom the phone");          // the cloud brings another
    check("read again", until([&] { return openings == 2; }) && text == "# One\nfrom the phone");
    put(root + "/One.md", "# One\nphone again");
    v.write(root + "/One.md", "# One\nmine again");          // before it was seen
    v.finish();
    QStringList both;
    for (const QString &n : QDir(root).entryList({"*.md"}, QDir::Files)) both << get(root + "/" + n);
    both.sort();
    same("neither is lost", both.join(" | "), "# One\nmine again | # One\nphone again");
    check("and it says so", until([&] { return told.size() == 1; }));

    const QString made = v.create("");
    check("made", until([&] { return path == made && text.isEmpty(); }));
    v.write(made, "Shopping: milk\nmore");
    v.settle(made, "Shopping: milk\nmore");
    check("takes its title's name", until([&] { return path == root + "/Shopping milk.md"; }) && get(path) == "Shopping: milk\nmore");
    const QString empty = v.create("");
    v.settle(empty, "");
    check("an empty one goes", until([&] { return !QFile::exists(empty); }));
    until([&] { return v.count() == 5; });
    // a new title goes to the notes that point at it
    put(root + "/Three.md", "[[Two]]");
    check("seen", until([&] { return v.count() == 6; }));
    v.open(root + "/sub/Two.md");
    v.write(root + "/sub/Two.md", "# Second\npão");
    v.settle(root + "/sub/Two.md", "# Second\npão");
    check("links follow", until([&] { return QFile::exists(root + "/sub/Second.md") && get(root + "/Three.md") == "[[Second]]"; }));
    if (!failed) std::printf("notes: ok\n");
    return failed ? 1 : 0;
}
