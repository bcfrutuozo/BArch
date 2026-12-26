// The settings between the two systems: two homes and the sealed copy they meet at.
#include "lightsettings.h"
#include "sealed.h"
#include "settingsync.h"

#include <QDateTime>
#include <QDirIterator>
#include <QTemporaryDir>

#include <cstdio>

static int failures = 0;
#define CHECK(x) \
    do { if (!(x)) { failures++; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

static void put(const QString &path, const QByteArray &data, int age = 0) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::ReadWrite | QIODevice::Truncate)) return;
    f.write(data);
    f.flush();
    f.setFileTime(QDateTime::currentDateTime().addSecs(-age), QFileDevice::FileModificationTime);
}
static QJsonObject get(const QString &path) { return lightsettings::readJson(path); }

static QByteArray raw(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

int main() {
    const QTemporaryDir tmp;
    const QByteArray key(sealed::kKey, 'k');
    {   // one format on both systems: sealed by another implementation (Python's cryptography)
        const auto o = sealed::open(QByteArray::fromHex("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f"), "keys", QByteArray::fromHex("424172636853310a000102030405060708090a0b756eefb97b3b029f5d69b39b16cda0f53c20bd7ebc96e021f63cea"));
        CHECK(o && *o == "{\"keys\":{}}");
        QByteArray f = sealed::seal(key, "a", "data");
        CHECK(sealed::open(key, "a", f) == QByteArray("data") && !f.contains("data") && f != sealed::seal(key, "a", "data"));
        CHECK(!sealed::open(key, "b", f) && !sealed::open(QByteArray(sealed::kKey, 'x'), "a", f));
        CHECK(sealed::open(key, "a", sealed::seal(key, "a", "")) == QByteArray(""));
        f[f.size() - 1] = static_cast<char>(f[f.size() - 1] ^ 1);
        CHECK(!sealed::open(key, "a", f) && !sealed::open(key, "a", "BArchS1\n"));
    }
    const QString win = tmp.path() + "/win", lin = tmp.path() + "/lin", mid = tmp.path() + "/mid";
    QDir().mkpath(mid);
    const QString keys = "/.config/barch/keys.json", board = "/.local/state/barch/dashboard.json", rgb = "/.local/state/barch/rgb.json";
    const auto copy = [&](const char *name) { return QJsonDocument::fromJson(sealed::open(key, name, raw(mid + '/' + name + ".sealed")).value_or("")).object(); };
    const auto windows = [&] { return settingsync::sync(win, mid, key, true); };
    const auto linux_ = [&] { return settingsync::sync(lin, mid, key, false); };

    // Linux alone writes no first copy
    put(lin + rgb, R"({"color":"red","base":"#ff0000"})");
    CHECK(!linux_() && !QFileInfo::exists(mid + "/rgb.sealed"));

    // Windows does, its video and the pictures along; Linux takes it all, in its own folders, and keeps its theme's color
    put(win + keys, R"({"keys":{"thumb1":{"do":"keys","keys":"f13"}}})");
    put(win + rgb, R"({"color":"accent","control":true,"base":"#112233"})");
    put(win + board, R"({"mode":"media","upload":"C:\\Users\\x\\.local\\share\\barch\\dashboard\\abc.mp4","uploadHash":"h"})");
    put(win + "/.local/share/barch/dashboard/abc.mp4", "video");
    put(win + "/.local/share/barch/dashboard/abc.png", "frame");
    put(win + "/.local/share/barch/dashboard-previews/Clock/1.gif", "gif");
    CHECK(!windows());
    CHECK(linux_());
    CHECK(get(lin + keys) == get(win + keys));
    CHECK(get(lin + rgb)["control"].toBool() && get(lin + rgb)["base"] == "#ff0000" && get(lin + rgb)["color"] == "accent");
    CHECK(get(lin + rgb + ".bak")["color"] == "red");
    CHECK(get(lin + board)["upload"].toString() == lin + "/.local/share/barch/dashboard/abc.mp4");
    CHECK(QFileInfo::exists(lin + "/.local/share/barch/dashboard/abc.mp4") && QFileInfo::exists(lin + "/.local/share/barch/dashboard/abc.png"));
    CHECK(QFileInfo::exists(lin + "/.local/share/barch/dashboard-previews/Clock/1.gif"));
    CHECK(!linux_() && !windows());          // nothing left to do
    CHECK(get(win + board)["upload"].toString().startsWith("C:"));

    // a change on Linux reaches Windows even with an older clock, and back
    put(lin + keys, R"({"keys":{"thumb1":{"do":"keys","keys":"f14"}}})", 90000);
    CHECK(!linux_() && windows());
    CHECK(get(win + keys) == get(lin + keys));
    put(win + keys, R"({"keys":{}})");
    CHECK(!windows() && linux_() && get(lin + keys)["keys"].toObject().isEmpty());

    // both changed (the disk was away): the newest, the other kept
    put(win + keys, R"({"keys":{"thumb2":{"do":"none"}}})", 100);
    windows();
    put(mid + "/keys.sealed", raw(mid + "/keys.sealed"), 100);
    put(lin + keys, R"({"keys":{"thumb3":{"do":"none"}}})");
    CHECK(!linux_() && copy("keys") == get(lin + keys) && copy("keys.bak")["keys"].toObject().contains("thumb2"));

    // a broken file, on either side, is nobody's change
    put(lin + keys, "{");
    CHECK(!linux_() && copy("keys")["keys"].toObject().contains("thumb3"));
    put(mid + "/keys.sealed", "{");
    CHECK(!windows() && get(win + keys)["keys"].toObject().contains("thumb2"));

    // the user's wallpapers start on either system, their pictures along; one taken off the list goes from both
    const QString photos = "/.local/share/barch/wallpapers/";
    put(lin + photos + "mine-0123456789-night.jpg", "gif night");
    put(lin + photos + "mine-0123456789-day.jpg", "gif day");
    put(lin + photos + "mine.json", R"({"scenes":[{"id":"mine-0123456789-night"},{"id":"mine-0123456789-day"},{"id":"../x"}],"out":[]})");
    CHECK(!linux_() && windows() && raw(win + photos + "mine-0123456789-day.jpg") == "gif day");
    QFile::remove(win + photos + "mine-0123456789-day.jpg");
    put(win + photos + "mine.json", R"({"scenes":[{"id":"mine-0123456789-night"}],"out":["ember"]})");
    CHECK(!windows() && !QFileInfo::exists(mid + "/wallpapers/mine-0123456789-day.jpg.sealed"));
    CHECK(linux_() && !QFileInfo::exists(lin + photos + "mine-0123456789-day.jpg") && raw(lin + photos + "mine-0123456789-night.jpg") == "gif night");

    // the pipelines' keys start on Linux; nothing readable is left on the shared disk; another key touches nothing
    put(lin + "/.config/barch/music.json", R"({"token":"secret-token"})");
    linux_();
    CHECK(windows() && get(win + "/.config/barch/music.json")["token"] == "secret-token");
    for (QDirIterator it(mid, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
        const QByteArray b = raw(it.next());
        CHECK(b.startsWith("BArchS1\n") || b == "{");
        CHECK(!b.contains("secret") && !b.contains("thumb") && !b.contains("gif"));
    }
    const QByteArray before = raw(mid + "/music.sealed");
    put(lin + "/.config/barch/music.json", R"({"token":"new"})");
    CHECK(!settingsync::sync(lin, mid, QByteArray(sealed::kKey, 'x'), false) && raw(mid + "/music.sealed") == before);

    // both make the same key from the token they share, and keep it when the token changes
    put(win + "/.config/barch/collector.json", R"({"token":"0123456789012345678901234567890123456789012"})");
    put(lin + "/.config/barch/collector.json", R"({"token":"0123456789012345678901234567890123456789012"})");
    const QByteArray k = settingsync::key(win);
    CHECK(k.size() == sealed::kKey && k == settingsync::key(lin));
    put(lin + "/.config/barch/collector.json", "{}");
    CHECK(settingsync::key(lin) == k && settingsync::key(mid).isEmpty());

    // Windows's version, for Limine's menu
    const QString v = settingsync::versionText("26300", "26H2", "10253");
    CHECK(v == "11 26H2 (26300.10253)" && settingsync::versionText("19045", "22H2", "1") == "10 22H2 (19045.1)");
    CHECK(settingsync::versionText("", "26H2", "1").isEmpty() && settingsync::versionText("26300", "26H2\nx", "1").isEmpty());
    CHECK(settingsync::noteVersion(mid, v) && raw(mid + "/../windows-version") == "11 26H2 (26300.10253)\n");
    CHECK(settingsync::noteVersion(mid, "") && raw(mid + "/../windows-version") == "11 26H2 (26300.10253)\n");

    std::printf("%s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
