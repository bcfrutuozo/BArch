// BArch Files (src/files): its rules, and a pane over a real folder made for the test.
#include "archive.h"
#include "core.h"
#include "folder.h"
#include "icons.h"
#include "trash.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>

#include <cstdio>
#include <functional>

using namespace files;
static int failed = 0;
static void same(const char *what, const QString &got, const QString &want) {
    if (got == want) return;
    std::printf("%s: \"%s\", not \"%s\"\n", what, qPrintable(got), qPrintable(want));
    ++failed;
}
static void check(const char *what, bool ok) { if (!ok) { std::printf("%s\n", what); ++failed; } }

static bool until(const std::function<bool()> &f) {
    QElapsedTimer t;
    t.start();
    while (!f() && t.elapsed() < 8000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return f();
}
static QString names(const Folder &f) {
    QStringList l;
    for (int i = 0; i < f.count(); ++i) l << f.at(i)["name"].toString();
    return l.join(' ');
}
static void write(const QString &path, const QByteArray &data) {
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size()) std::abort();
}

static void rules() {
    same("bytes", sizeText(999), "999 B");
    same("kilobytes", sizeText(9800), "9.8 KB");
    same("no 1000 KB", sizeText(999900), "1.0 MB");
    same("gigabytes", sizeText(412000000000), "412 GB");

    const QDateTime now(QDate(2026, 12, 26), QTime(22, 0));
    same("today", whenText(QDateTime(QDate(2026, 12, 26), QTime(9, 5)), now), "Today 09:05");
    same("yesterday", whenText(QDateTime(QDate(2026, 12, 25), QTime(23, 59)), now), "Yesterday 23:59");
    same("this year", whenText(QDateTime(QDate(2026, 3, 2), QTime(16, 2)), now), "2 Mar 16:02");
    same("before", whenText(QDateTime(QDate(2025, 12, 31), QTime(16, 2)), now), "31 Dec 2025");

    check("accents", nameMatches(QString::fromUtf8("Declaração 2026.pdf"), "declaracao"));
    check("words in any order", nameMatches("replay-2026-12-26.mkv", "mkv replay"));
    check("pattern", nameMatches("a.TXT", "*.txt") && !nameMatches("a.txt.gz", "*.txt"));
    check("nothing matches nothing", !nameMatches("a", " "));

    const QList<Root> roots{{"Home", "/home/me"}, {"System", "/"}, {"NAS", "/mnt/nas"}};
    const auto trail = [&](const QString &p) { QStringList l; for (const Crumb &c : crumbs(p, roots)) l << c.label + '=' + c.path; return l.join(' '); };
    same("home's crumbs", trail("/home/me/BArch/docs"), "Home=/home/me BArch=/home/me/BArch docs=/home/me/BArch/docs");
    same("not a longer name", trail("/home/men"), "System=/ home=/home men=/home/men");
    same("a share's", trail("/mnt/nas/media"), "NAS=/mnt/nas media=/mnt/nas/media");
    QStringList win;
    for (const Crumb &c : crumbs("C:/Users/me", {{"System (C:)", "C:/"}})) win << c.label + '=' + c.path;
    same("Windows'", win.join(' '), "System (C:)=C:/ Users=C:/Users me=C:/Users/me");
    win.clear();
    for (const Crumb &c : crumbs("//nas/media/x", {})) win << c.label + '=' + c.path;
    same("a server's", win.join(' '), "nas/media=//nas/media x=//nas/media/x");

    same("home", typedPath("~/x/../y/", "/tmp", "/home/me"), "/home/me/y");
    same("from here", typedPath("docs", "/tmp", "/home/me"), "/tmp/docs");
    same("an address", typedPath("file:///tmp/a%20b", "/", "/home/me"), "/tmp/a b");
    same("quoted", typedPath("'/tmp/a b'", "/", "/home/me"), "/tmp/a b");
    same("nothing", typedPath("  ", "/tmp", "/home/me"), "/tmp");

    const auto mounts = parseMounts("36 1 0:31 /@ / rw,noatime shared:1 - btrfs /dev/mapper/c rw\n"
                                    "90 36 0:50 / /mnt/nas/my\\040media rw,relatime shared:2 - cifs //nas/media rw\n"
                                    "91 36 0:51 / /mnt/nas/games ro - cifs //nas/games rw\n");
    check("mounts", mounts.size() == 3 && mounts[1].target == "/mnt/nas/my media" && mounts[2].readOnly && !mounts[0].readOnly);
    const auto shares = networkPlaces(mounts);
    check("one server, one place", shares.size() == 1 && shares[0].path == "/mnt/nas" && shares[0].label == "NAS");

    const auto disks = parseVolumes(R"({"blockdevices":[
      {"path":"/dev/sda","fstype":null,"size":8,"rm":true,"hotplug":true,"mountpoints":[],"children":[{"path":"/dev/sda1","label":"STICK","fstype":"vfat","size":8000000000,"rm":true,"hotplug":true,"mountpoints":[null]}]},
      {"path":"/dev/zram0","fstype":"swap","size":8,"rm":false,"hotplug":false,"mountpoints":["[SWAP]"]},
      {"path":"/dev/n1","fstype":null,"size":8,"rm":false,"hotplug":false,"mountpoints":[],"children":[
        {"path":"/dev/n1p1","fstype":"vfat","size":8,"rm":false,"hotplug":false,"mountpoints":["/boot"],"parttypename":"EFI System"},
        {"path":"/dev/n1p2","fstype":"crypto_LUKS","size":8,"rm":false,"hotplug":false,"mountpoints":[],"children":[{"path":"/dev/mapper/c","fstype":"btrfs","size":8,"rm":false,"hotplug":false,"mountpoints":["/home","/var/log","/"]}]},
        {"path":"/dev/n1p4","fstype":"BitLocker","size":8,"rm":false,"hotplug":false,"mountpoints":[]}]},
      {"path":"/dev/n0p1","label":"Games","fstype":"ntfs","size":8,"rm":false,"hotplug":false,"mountpoints":["/games"]}]})");
    QStringList told;
    for (const Volume &v : disks) told << v.label + ':' + v.path + (v.removable ? "!" : "") + (v.mounted ? "" : "?");
    same("disks", told.join(' '), "STICK:!? System:/ Games:/games");

    const QByteArray status(" M docs/cli.md\0?? agent/new.py\0?? tools/\0R  a.txt\0old.txt\0A  b.txt\0", 71);
    auto tags = gitTags(status, "");
    check("git at the top", tags.value("docs") == "changed" && tags.value("agent") == "changed" && tags.value("tools") == "new" && tags.value("a.txt") == "changed" && tags.value("b.txt") == "new" && !tags.contains("old.txt"));
    tags = gitTags(status, "agent/");
    check("git further down", tags.size() == 1 && tags.value("new.py") == "new");

    const Line l = findInText("one\ntwo Three\nthree\n", "THREE");
    check("a text's line", l.found && l.number == 2 && l.text == "two Three");
    check("not in a binary", !findInText(QByteArray("three\0three", 11), "three").found);

    const QByteArray wide("\xFF\xFEo\0i\0\n\0t\0w\0o\0", 14), swapped("\xFE\xFF\0o\0i", 6);
    check("Windows' two-byte text", !looksBinary(wide) && lettersOf(wide) == Letters::Utf16 && decoded(wide, Letters::Utf16).mid(1) == "oi\ntwo" && findInText(wide, "TWO").number == 2);
    check("and the other way round", !looksBinary(swapped) && decoded(swapped, lettersOf(swapped)).mid(1) == "oi");
    check("an old program's accents", lettersOf("a\xE7\xE3o") == Letters::Latin && decoded("a\xE7\xE3o", Letters::Latin) == QString::fromUtf8("ação"));
    check("a letter cut at the end is still UTF-8", lettersOf("a\xC3") == Letters::Utf8);
    check("a log with zeros is looked at, a program is not", looksBinary(QByteArray("LOG\0\0one line", 13)) && mostlyText(QByteArray("LOG\0\0one line", 13)) && !mostlyText(QByteArray("\1\2\3\0\4\5ab", 8)));

    const QVariantMap c{{"keyword", "k"}, {"string", "s"}, {"comment", "c"}, {"name", "n"}, {"number", "d"}};
    same("no markup from a file", highlight("<b>&</b>", "txt", c), "&lt;b&gt;&amp;&lt;/b&gt;");
    same("python", highlight("def f(): # <x>", "py", c), "<font color=\"k\">def</font> <font color=\"n\">f</font>(): <font color=\"c\"># &lt;x&gt;</font>");
    same("a string that never ends", highlight("x = \"a\\", "py", c), "x = <font color=\"s\">&quot;a\\</font>");
    same("kinds", kindOf("a.mkv") + ' ' + kindOf("a.jpg") + ' ' + kindOf("a.ts") + ' ' + kindOf("a.py") + ' ' + kindOf("a.pdf"), "video image text text pdf");
}

static void pane() {
    QTemporaryDir tmp;
    const QString root = QFileInfo(tmp.path()).canonicalFilePath();
    write(root + "/b10.txt", "needle here\n");
    write(root + "/b9.txt", "123456");
    write(root + "/.secret", "needle");
    write(root + "/sub/deep/c.txt", "first\nthe NEEDLE is on line two\n");
    write(root + "/sub/d.bin", QByteArray("\0needle", 7));
    QDir().mkpath(root + "/empty");
    write(root + "/sub/.dot", "x");

    Folder f;
    f.open(root);
    check("listed", until([&] { return !f.loading(); }));
    same("folders first, 9 before 10", names(f), "empty sub b9.txt b10.txt");
    check("folders counted", until([&] { return f.at(1)["size"] == "3 items"; }));
    f.setHidden(true);
    same("hidden ones", names(f), "empty sub .secret b9.txt b10.txt");
    f.setHidden(false);
    f.sortBy("size");
    same("the largest first", names(f), "sub empty b10.txt b9.txt");
    f.order("name", false);

    f.pick(2);
    f.range(3);
    same("a range", f.summary(), "4 items  ·  2 selected (18 B)");
    write(root + "/a.txt", "x");          // what is selected stays so when the folder changes
    check("seen by itself", until([&] { return f.count() == 5; }));
    same("in its place", names(f), "empty sub a.txt b9.txt b10.txt");
    check("still selected", f.selection().size() == 2 && f.currentPath().endsWith("b10.txt"));
    QFile::remove(root + "/b10.txt");
    check("gone by itself", until([&] { return f.count() == 4; }));
    check("no longer selected", f.selection().size() == 1);

    f.open(root + "/sub");
    until([&] { return !f.loading(); });
    f.up();
    until([&] { return !f.loading(); });
    check("up selects where it was", f.currentPath() == root + "/sub");
    f.back();
    check("back", f.path() == root + "/sub" && f.canForward());
    f.forward();
    until([&] { return !f.loading(); });
    f.open(root + "/a.txt");
    check("a file opens its folder", until([&] { return !f.loading() && f.path() == root && f.currentPath() == root + "/a.txt"; }));
    check("letters", f.at(f.typed("b"))["name"] == "b9.txt" && f.typed("zz") == -1);

    f.search("*.txt", false);
    check("found by name", until([&] { return !f.searching(); }));
    same("everywhere under it", names(f), "a.txt b9.txt c.txt");
    same("where", f.at(2)["where"].toString(), "sub/deep");
    f.search("needle", true);
    until([&] { return !f.searching(); });
    same("a text, never a binary nor a hidden one", names(f), "c.txt");
    same("its line", f.at(0)["line"].toString(), "2:  the NEEDLE is on line two");
    f.clearSearch();
    same("back to the folder", names(f), "empty sub a.txt b9.txt");

    f.open(root + "/nowhere");
    check("a folder that is not there says so", until([&] { return !f.loading(); }) && !f.error().isEmpty() && f.count() == 0);
    f.up();
    check("and goes up", until([&] { return !f.loading(); }) && f.path() == root && f.error().isEmpty());

    write(root + "/fstab", "UUID=1 / btrfs\n");
    write(root + "/tool", QByteArray("\177ELF\0\0", 6));
    check("a text with no extension can be edited, a program cannot", editable(root + "/fstab") && !editable(root + "/tool") && !editable(root) && !editable(root + "/x.png"));
    until([&] { return f.count() == 6; });

    { Folder gone; gone.open(root); gone.search("a", true); }          // closed in the middle of its work
    QCoreApplication::processEvents();

    if (QProcess::execute("git", {"-C", root, "init", "-q"}) == 0) {
        f.refresh();
        check("git's tags", until([&] { return f.at(2)["tag"] == "new"; }));
    }
}

static void trash() {
    QTemporaryDir tmp;
    const QString root = QFileInfo(tmp.path()).canonicalFilePath(), t = root + "/Trash";
    write(root + "/precious/keep.txt", "keep");
    for (const char *n : {"a.txt", ".hidden", "dir/deep/b.txt"}) write(t + "/files/" + n, "x");
    for (const char *n : {"a.txt", ".hidden", "dir"}) write(t + "/info/" + n + ".trashinfo", "[Trash Info]");
    write(root + "/files/c.txt", "x");
#ifndef Q_OS_WIN
    QFile::link(root + "/precious", t + "/files/link");
    write(t + "/info/link.trashinfo", "[Trash Info]");
    QFile::setPermissions(t + "/files/dir/deep", QFile::ReadOwner | QFile::ExeOwner);          // thrown away read-only
    QFile::link(root + "/precious", t + "/files/dir/inner");
#endif
    const Purged bad = purge(t, {"../../precious", "..", ".", "", "dir/deep", t + "/files/a.txt"});
    check("only names", bad.done == 0 && bad.failed.size() == 6 && QFile::exists(t + "/files/dir/deep/b.txt") && QFile::exists(t + "/files/a.txt"));
    check("only a trash", purge(root, {"c.txt"}).done == 0 && QFile::exists(root + "/files/c.txt"));
    check("one of them", purge(t, {"a.txt"}).done == 1 && !QFile::exists(t + "/files/a.txt") && !QFile::exists(t + "/info/a.txt.trashinfo") && QFile::exists(t + "/files/.hidden"));
    const Purged all = purge(t, trashNames(t));
    check("all of it, read-only folders too", all.failed.isEmpty() && trashNames(t).isEmpty() && QDir(t + "/info").entryList(QDir::Files | QDir::Hidden).isEmpty());
    check("never what a link points to", QFile::exists(root + "/precious/keep.txt"));
#ifndef Q_OS_WIN
    QDir().mkpath(root + "/two/Trash");
    QFile::link(root + "/precious", root + "/two/Trash/files");
    check("nor a trash that is a link", purge(root + "/two/Trash", {"keep.txt"}).done == 0 && QFile::exists(root + "/precious/keep.txt"));
#endif
}

#ifndef Q_OS_WIN
// throwing away and putting back, in a home made for the test
static void throwing() {
    QTemporaryDir tmp;
    const QString home = QFileInfo(tmp.path()).canonicalFilePath() + "/home";
    QDir().mkpath(home);
    const QByteArray before = qgetenv("HOME"), data = qgetenv("XDG_DATA_HOME");
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_DATA_HOME", (home + "/.local/share").toUtf8());
    const QString t = homeTrash();
    same("the test's trash", t, home + "/.local/share/Trash");
    write(home + "/docs/ação 100%\n.txt", "one");
    const QString odd = home + "/docs/ação 100%\n.txt";
    Throwing r = toTrash({odd});
    check("thrown away", r.done.size() == 1 && !QFile::exists(odd) && trashNames(t).size() == 1);
    same("where it was", origin(t, r.done.value(0).name).path, odd);
    check("when", qAbs(origin(t, r.done.value(0).name).when.secsTo(QDateTime::currentDateTime())) < 5);
    write(odd, "two");
    const Throwing again = toTrash({odd});
    check("the same name twice", again.done.size() == 1 && again.done.value(0).name != r.done.value(0).name && trashNames(t).size() == 2);
    QString error;
    const QList<Entry> shown = listFolder(t + "/files", &error);
    check("the list says where from", shown.size() == 2 && shown[0].where == home + "/docs");
    check("back", restore(t, {again.done.value(0).name}).back == QStringList{odd});
    const Restoring taken = restore(t, {r.done.value(0).name});
    check("back beside what took its name", taken.back.size() == 1 && taken.back[0] != odd && QFile::exists(odd) && QFile::exists(taken.back[0]) && trashNames(t).isEmpty() && QDir(t + "/info").isEmpty());
    // a read-only folder, a link, and a folder that is gone when it comes back
    write(home + "/gone/ro/in.txt", "x");
    QFile::setPermissions(home + "/gone/ro", QFile::ReadOwner | QFile::ExeOwner);
    QFile::link("/etc", home + "/gone/link");
    r = toTrash({home + "/gone/ro", home + "/gone/link"});
    check("read-only folder and a link", r.done.size() == 2 && r.failed.isEmpty() && QFile::exists("/etc/hostname"));
    QDir().rmdir(home + "/gone");
    check("its folder is made again", restore(t, trashNames(t)).back.size() == 2 && QFile::exists(home + "/gone/ro/in.txt") && !QFileInfo(home + "/gone/ro").isWritable() && QFileInfo(home + "/gone/link").isSymLink());
    r = toTrash({home, QFileInfo(home).path(), t, home + "/.local", home + "/not there"});
    check("never the home, what holds it, nor the trash", r.done.isEmpty() && r.failed.size() + r.homeless.size() == 5 && QFile::exists(odd));
    engine::Control c;
    Purged e = erase({home, QFileInfo(home).path(), "relative"}, c);
    check("nor for good", e.done == 0 && e.failed.size() == 3 && QFile::exists(odd));
    e = erase({home + "/gone/link", home + "/gone/ro"}, c);
    check("for good, a link without what it points to", e.done == 2 && e.failed.isEmpty() && QFile::exists("/etc/hostname") && QDir(home + "/gone").isEmpty());
    qputenv("HOME", before);
    if (data.isNull()) qunsetenv("XDG_DATA_HOME"); else qputenv("XDG_DATA_HOME", data);
}
#endif

static void selecting() {
    QTemporaryDir tmp;
    for (int i = 0; i < 10; ++i) write(tmp.path() + "/" + QString::number(i), "x");
    write(tmp.path() + "/.~barch-abc-1.part", "x");
    Folder f;
    f.setHidden(true);
    f.open(tmp.path());
    check("a piece of a copy is not shown", until([&] { return f.count() == 10; }));
    f.pick(9);
    f.bandStart(false);
    f.band(1, 3, 0, 0, 1);
    same("a band down the list", QString::number(f.selection().size()) + QFileInfo(f.selection().value(0)).fileName(), "31");
    f.band(1, 1, 0, 0, 1);
    check("and back", f.selection().size() == 1);
    f.bandStart(true);
    f.band(1, 7, 1, 2, 4);          // rows of four: 5 6 9
    check("in the grid, besides what was selected", f.selection().size() == 4);
    write(tmp.path() + "/new", "x");
    f.reveal({tmp.path() + "/new", tmp.path() + "/3"});
    check("shown once they are there", until([&] { return f.count() == 11; }) && f.selection().size() == 2 && f.current() == 3);
}

static void packed() {
    const QList<Packed> l = parseTar(
        "drwxr-xr-x  0 1000   1000        0 Dec 27 00:04 x/\n"
        "lrwxrwxrwx  0 1000   1000        0 Dec 27 00:04 x/lnk -> /etc\n"
        "-rw-r--r--  0 some one 3000 Mar 02 2019 x/a\\303\\247\\303\\243o/b  c.txt\n"
        "-rw-r--r--  0 0      0           3 Jan 05 10:00 ../../etc/a#b\\\\c.txt\n"
        "hrw-r--r--  0 0      0           0 Dec 27 00:04 x/hard link to x/lnk\n"
        "bsdtar: something it had to say\n", QDate(2026, 12, 27));
    QStringList n;
    for (const Packed &p : l) n << p.name + (p.dir ? "/" : "");
    same("a listing, with the folders nobody wrote down", n.join('|'), "x/|x/lnk|x/ação/|x/ação/b  c.txt|etc/|etc/a#b\\c.txt|x/hard");
    if (l.size() != 7) return;
    check("a link is one", l[1].link && !l[1].dir);
    same("a size, with a space in the owner", QString::number(l[3].size), "3000");
    same("an old date has its year", l[3].modified.toString("yyyy-MM-dd"), "2019-03-02");
    same("this month", l[0].modified.toString("yyyy-MM-dd HH:mm"), "2026-12-27 00:04");
    same("read in January, December was last year", parseTar("-rw-r--r-- 0 0 0 1 Dec 30 10:00 a\n", QDate(2027, 1, 3)).value(0).modified.toString("yyyy"), "2026");
    QStringList in;
    for (const Packed &p : packedIn(l, "x")) in << p.name;
    in.sort();
    same("one folder of it", in.join('|'), "ação|hard|lnk");
    same("a pattern is only the name", tarPattern("a [1]*?\\"), "a \\[1\\]\\*\\?\\\\");
    same("the name without the ending", archiveStem("a.b.tar.zst") + "," + archiveStem("x.ZIP") + "," + archiveStem(".zip"), "a.b,x,.zip");

    QTemporaryDir tmp;
    const QString root = tmp.path();
    write(root + "/a.zip", "x");
    write(root + "/dir.zip/f", "x");
    same("inside an archive", within(root + "/a.zip/b/c.zip").inside, "b/c.zip");
    same("the archive itself", within(root + "/a.zip").file + within(root + "/a.zip").inside, root + "/a.zip");
    check("a folder with an archive's name is a folder", within(root + "/dir.zip/f").file.isEmpty());
}

static void filters() {
    const QDateTime now(QDate(2026, 12, 27), QTime(12, 0));
    const auto ok = [&](const Filter &f, const QString &kind, const QString &name, qint64 size = 5, int days = 0) { return passes(f, kind, name, size, now.addDays(-days), now); };
    check("no filter", ok({}, "other", "a"));
    check("a kind", ok({"image", "", ""}, "image", "a.png") && !ok({"image", "", ""}, "text", "a.txt"));
    check("documents", ok({"document", "", ""}, "pdf", "a.pdf") && ok({"document", "", ""}, "other", "a.DOCX") && !ok({"document", "", ""}, "folder", "a.docx"));
    check("sizes", ok({"", "1M", ""}, "text", "a", 1000000) && !ok({"", "1M", ""}, "text", "a", 999999) && ok({"", "small", ""}, "text", "a", 999999) && !ok({"", "small", ""}, "folder", "a"));
    check("today and the week", !ok({"", "", "today"}, "text", "a", 5, 1) && ok({"", "", "week"}, "text", "a", 5, 6) && !ok({"", "", "week"}, "text", "a", 5, 7));

    QTemporaryDir tmp;
    write(tmp.path() + "/a.txt", "one");
    write(tmp.path() + "/p.png", "x");
    write(tmp.path() + "/in/b.txt", "two");
    Folder f;
    f.open(tmp.path());
    check("listed", until([&] { return f.count() == 3; }));
    f.setFilter("type", "text");
    check("a filter with no name typed", until([&] { return !f.searching() && names(f) == "a.txt b.txt"; }));
    f.setDeep(false);
    check("only this folder", until([&] { return !f.searching() && names(f) == "a.txt"; }));
    f.setFilter("type", "");
    check("without it, the folder again", until([&] { return f.count() == 3; }));
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    rules();
    pane();
    trash();
#ifndef Q_OS_WIN
    throwing();
#endif
    selecting();
    packed();
    filters();
    std::printf(failed ? "%d failed\n" : "files: ok\n", failed);
    return failed ? 1 : 0;
}
