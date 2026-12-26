// The sidebar's list and its search (qml/sections.js): test_sections <sections.js> <hypr.js>
#include <QCoreApplication>
#include <QFile>
#include <QJSEngine>

#include <cstdio>

static int failed = 0;

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QFile js(argv[1]), hypr(argv[2]);
    if (argc < 3 || !js.open(QIODevice::ReadOnly) || !hypr.open(QIODevice::ReadOnly)) return 2;
    QJSEngine engine;
    const QJSValue loaded = engine.evaluate(QString::fromUtf8(js.readAll()).remove(".pragma library"), argv[1]);
    if (loaded.isError()) { std::printf("%s\n", qPrintable(loaded.toString())); return 1; }
    const auto run = [&](const QString &code) { return engine.evaluate(code).toString(); };
    const auto first = [&](const char *query, const char *where) {
        engine.globalObject().setProperty("q", QString::fromUtf8(query));
        const QString got = run("(find(all, q)[0] || { where: '-' }).where");
        if (got != where) { std::printf("\"%s\": %s, not %s\n", query, qPrintable(got), where); ++failed; }
    };
    // by name, by the beginning of it, in pieces
    first("wallpaper", "look/wallpaper");
    first("wall", "look/wallpaper");
    first("wall paper", "look/wallpaper");
    first("Music", "music");
    first("music covers", "music/covers");
    first("lighting", "machine/lighting");
    first("light", "machine/lighting");
    first("night light", "hypr/nightlight");
    first("nas", "house/nas");
    first("gpu", "system/gpu");
    first("backup", "backup");
    // by what is on the page, in either language, accents or not
    first("rgb", "machine/lighting");
    first("blur", "hypr/options/decoration");
    first("pfsense", "house/firewalls");
    first("papel de parede", "look/wallpaper");
    first("iluminação", "machine/lighting");
    first("Música", "music");
    first("atalhos", "hypr/binds");
    first("dublagem", "video/dub");
    first("livros", "books");
    // a typo, and nothing at all
    first("walpaper", "look/wallpaper");
    first("ligthing", "machine/lighting");
    first("xyzzyq", "-");
    first("   ", "-");
    // every place is found by its own label, says where it is, and its words are in the form the search compares
    const QString bad = run(R"(places(all).filter(p => !find(all, p.label).slice(0, 6).some(f => f.where === p.where)
        || !p.icon || (p.where.indexOf("/") > 0) !== (p.under !== "")).map(p => p.where).join(" "))");
    if (!bad.isEmpty()) { std::printf("not found by its label: %s\n", qPrintable(bad)); ++failed; }
    const QString twice = run("places(all).map(p => p.where).filter((w, i, l) => l.indexOf(w) !== i).join(' ')");
    if (!twice.isEmpty()) { std::printf("twice: %s\n", qPrintable(twice)); ++failed; }
    // the parts of Hyprland's options are sections hypr.js has
    const QString options = QString::fromUtf8(hypr.readAll());
    const QStringList parts = run("all.filter(s => s.id === 'hypr')[0].pages[0].parts.map(p => p.id).join(' ')").split(' ');
    for (const QString &id : parts)
        if (!options.contains("{ id: \"" + id + "\",")) { std::printf("no such option section: %s\n", qPrintable(id)); ++failed; }
    if (!failed) std::printf("ok\n");
    return failed ? 1 : 0;
}
