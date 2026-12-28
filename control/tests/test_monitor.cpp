// BArch Monitor (src/monitor): what /proc and the cgroups say, the order of the list, and a process of our own ended.
#include "board.h"
#include "hardware.h"
#include "hub.h"
#include "sampler.h"
#include "table.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QProcess>
#include <QThread>

#include <cstdio>
#include <unistd.h>

using namespace monitor;
static int failed = 0;
static void check(const char *what, bool ok) { if (!ok) { std::printf("%s\n", what); ++failed; } }
static void owner(const char *cgroup, const char *id, const char *kind) {
    const Owner o = ownerOf(QString("0::") + cgroup);
    if (o.id != id || o.kind != kind) { std::printf("%s: %s (%s)\n", cgroup, qPrintable(o.id), qPrintable(o.kind)); ++failed; }
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    Stat s;
    check("a name with everything in it", parseStat("12 (a) b (c) S 7 12 12 0 -1 4194304 1 0 0 0 100 50 0 0 20 5 9 0 777 1 2", &s) && s.name == "a) b (c" && s.parent == 7 && s.ticks == 150 && s.nice == 5 && s.threads == 9 && s.start == 777);
    check("half a line", !parseStat("12 (a) S 7", &s) && !parseStat("", &s));
    const auto cpu = parseCpu("cpu  10 0 10 70 10 0 0 0 5 0\ncpu0 1 0 1 7 1 0 0 0 0 0\nintr 5\n");
    check("processor", cpu.size() == 2 && cpu[0].busy == 20 && cpu[0].all == 100);
    check("memory", parseMem("MemTotal:       64 kB\nHugePages: 0\n")["MemTotal"] == 65536);
    const Flow d = parseDisks(" 259 0 nvme0n1 1 0 10 0 1 0 20 0 0 0 0\n 259 1 nvme0n1p1 1 0 10 0 1 0 20 0 0 0 0\n 253 0 dm-0 1 0 99 0 1 0 99 0 0 0 0\n");
    check("disks once", d.in == 5120 && d.out == 10240);
    check("network", parseNet("  lo: 9 0 0 0 0 0 0 0 9 0\n eth0: 100 1 0 0 0 0 0 0 200 1 0\n", {"eth0"}).out == 200);
    const auto k = parseSs("ESTAB 0 0 10.0.0.1:5 10.0.0.2:443 users:((\"a b\",pid=12,fd=3),(\"a b\",pid=13,fd=3))\n\t cubic bytes_sent:50 bytes_acked:51 bytes_received:70 x\nESTAB 0 0 1:1 2:2 \n\t cubic\n");
    check("connections", k.size() == 2 && k[0].pids == QList<int>{12, 13} && k[0].bytes.in == 70 && k[0].bytes.out == 50 && k[1].pids.isEmpty());

    const char *u = "/user.slice/user-1000.slice/user@1000.service/";
    const auto in = [&](const char *rest) { return QByteArray(u) + rest; };
    owner(in("app.slice/app-graphical.slice/app-Hyprland-foot-49183ab2.scope"), "foot", "app");
    owner(in("app.slice/app-graphical.slice/app-Hyprland-brave\\x2dorigin-d289af95.scope"), "brave-origin", "app");
    owner(in("app.slice/app-graphical.slice/app-Nextcloud@autostart.service"), "Nextcloud", "app");
    owner(in("app.slice/app-org.chromium.Chromium.slice/app-org.chromium.Chromium-578088.scope"), "org.chromium.Chromium", "app");
    owner(in("session.slice/wayland-wm@hyprland.desktop.service"), "Hyprland", "session");
    owner(in("session.slice/pipewire.service"), "pipewire", "session");
    owner(in("app.slice/barch-events.service"), "barch-events", "service");
    owner(in("app.slice/app-dbus\\x2d:1.2\\x2dorg.x.slice/dbus-:1.2-org.freedesktop.secrets@0.service"), "org.freedesktop.secrets", "service");
    owner(in("init.scope"), "systemd", "session");
    owner("/system.slice/sshd.service", "sshd", "system");
    owner("/", "kernel", "kernel");
    check("pretty", pretty("org.gnome.Loupe") == "Loupe" && pretty("wl-paste") == "wl-paste");

    Programs programs;
    programs.add("brave-origin", "[Desktop Entry]\nName=Brave Origin\nIcon=b\nExec=env A=1 /usr/bin/brave-origin %U\n[Desktop Action x]\nName=New Window\n");
    check("a value of Steam's", acf("\"AppState\"\n{\n\t\"appid\"\t\t\"10\"\n\t\"name\"\t\t\"The \\\"Game\\\"\"\n\t\"x\"\n\t{\n\t\t\"name\" \"no\"\n}}", "name") == "The \"Game\"" && acf("", "name").isEmpty());
    check("its name", programs.of("brave-origin").name == "Brave Origin");
    const auto p = [](int pid, const char *id, const char *kind, double cpu, double memory) { Process x; x.pid = pid; x.name = x.title = QString("p%1").arg(pid); x.owner = {id, kind}; x.use.cpu = cpu; x.use.memory = memory; return x; };
    const QList<Process> all{p(1, "brave-origin", "app", 5, 100), p(2, "foot", "app", 7, 10), p(3, "brave-origin", "app", 6, 100)};
    const auto keys = [&](const Wish &w) { QStringList l; for (const Row &r : arrange(all, programs, w)) l << (r.depth ? ">" : "") + r.key; return l.join(' '); };
    check("grouped", keys({}) == "app:brave-origin app:foot" && arrange(all, programs, {})[0].at["cpu"].toDouble() == 11 && arrange(all, programs, {})[0].at["name"] == "Brave Origin");
    check("opened", keys({.open = {"app:brave-origin"}}) == "app:brave-origin >3 >1 app:foot");
    check("flat", keys({.flat = true}) == "2 3 1" && keys({.sort = "memory", .flat = true}) == "1 3 2");
    check("found", keys({.filter = "origin"}) == "app:brave-origin" && keys({.filter = "brave p3"}) == "app:brave-origin" && keys({.filter = "zz"}).isEmpty());
    const auto pids = [&](const Wish &w, const char *key) { QStringList l; for (const Process &x : meant(all, programs, w, key)) l << QString::number(x.pid); return l.join(' '); };
    check("a row stands for what it shows", pids({}, "app:brave-origin") == "1 3" && pids({.filter = "p3"}, "app:brave-origin") == "3" && pids({.filter = "p3"}, "app:foot").isEmpty() && pids({}, "2") == "2");
    check("by name", keys({.sort = "name", .down = false}) == "app:brave-origin app:foot");

    // for real: a process that spins, found, stopped, let go and ended
    QProcess spin;
    spin.start("sh", {"-c", "while :; do :; done"});
    spin.waitForStarted();
    const int pid = int(spin.processId());
    Sampler sampler;
    sampler.look();
    QThread::msleep(500);
    QElapsedTimer t;
    t.start();
    const Look l = sampler.look();
    std::printf("a look: %lld ms, %d processes\n", t.elapsed(), int(l.all.size()));
    const auto it = std::find_if(l.all.cbegin(), l.all.cend(), [&](const Process &x) { return x.pid == pid; });
    check("it is there, using a thread", it != l.all.cend() && it->use.cpu > 50 && it->use.cpu < 130);
    check("the machine", l.up > 0);
    if (it != l.all.cend()) {
        check("another's number", act(pid, it->stat.start + 1, "kill").isEmpty() && !spin.waitForFinished(200));          // not the same process: left alone
        check("paused", act(pid, it->stat.start, "pause").isEmpty());
        QThread::msleep(100);
        const Look now = sampler.look();
        check("it says so", std::any_of(now.all.cbegin(), now.all.cend(), [&](const Process &x) { return x.pid == pid && x.stat.state == 'T'; }));
        act(pid, it->stat.start, "go");
        check("ended", act(pid, it->stat.start, "end").isEmpty() && spin.waitForFinished(2000));
    }
    // ---- the sensors
    const auto ticks = parseTicks(" 259 0 nvme0n1 1 0 10 5 1 0 20 5 0 40 10 0 0\n 259 1 nvme0n1p1 1 0 10 0 1 0 20 0 0 9 0 0 0\n 253 0 dm-0 1 0 99 0 1 0 99 0 0 9 0 0 0\n");
    check("disks' ticks", ticks.size() == 1 && ticks["nvme0n1"].read == 5120 && ticks["nvme0n1"].write == 10240 && ticks["nvme0n1"].busy == 40);
    check("pressure", parsePressure("some avg10=1.25 avg60=0.00 avg300=0.00 total=1\nfull avg10=9 a") == 1.25 && std::isnan(parsePressure("")));
    check("throttled", throttled(0x4) == "at its power limit" && throttled(0).isEmpty() && throttled(0x48) == "too hot");
    Track track;
    for (double v : {50.0, 60.0, 40.0}) track.take({"A", "b", "temp", v, 65}, v, 100);
    check("a track", track.low == 40 && track.top == 60 && track.average() == 50 && track.count == 3 && track.state() == 0 && track.past.size() == 3);
    track.take({"A", "b", "temp", 59, 65}, 4, 100);
    check("close to its limit", track.state() == 1);
    track.take({"A", "b", "temp", 65, 65}, 5, 100);
    check("at its limit", track.state() == 2);
    track.forget(); track.take({"A", "b", "temp", 41, 65}, 6, 100);
    check("counted again", track.low == 41 && track.top == 41 && track.average() == 41 && track.past.size() == 6);
    for (int i = 0; i < 400; ++i) track.take({"A", "b", "temp", 41, 65}, 7 + i, 100);
    check("only the last ones", track.past.size() <= 300 && track.past.size() >= 100);
    Track span;
    for (int k = 0; k < 10; ++k) span.take({"d", "n", "load", double(k)}, 100 + k, 3600);
    const QVariantMap o = span.said(102, 105);
    check("a period's numbers", o["low"].toDouble() == 2 && o["top"].toDouble() == 5 && o["average"].toDouble() == 3.5 && o["begin"].toDouble() == 102 && o["end"].toDouble() == 105);
    check("a period with nothing in it", span.said(200, 300).isEmpty());
    Track w;
    const auto said = [&](double v) { w.last = {"A", "b", "temp", v, NAN}; return w.crossed(80); };
    check("a spike is not said", !said(90) && !said(70) && !said(90) && !said(90));
    check("said once", said(90) && !said(90) && !said(79));
    check("again only after it went well below", !said(90) && !said(90) && !said(90) && !said(70) && !said(90) && !said(90) && said(90));
    check("a cell", cell("a,b") == "\"a,b\"" && cell("a\"") == "\"a\"\"\"" && cell("a b") == "a b");

    // ---- one reader for all
    check("due", due(1000, 1000, 1000) && due(960, 1000, 1000) && !due(1000, 2000, 1000) && due(1990, 2000, 1000) && !due(20000, 30000, 2000));
    const QList<Reading> four{{"Processor", "All of it", "load", 10, NAN, "cpu.pct"}, {"Processor", "Tctl, what the fans follow", "temp", 50, 95, "cpu.temp"}, {"Memory", "Used", "data", 8e9, 64e9, "ram.used_gb"}, {"Network a", "Received", "rate", 100, 125e6, {}}};
    QList<Reading> later = four;
    later[0].value = 30; later[1].value = 60;
    Sum sum;
    sum.add(four); sum.add(later);
    const QList<Reading> mean = sum.take(later);
    check("the average of a load, the last of a temperature", mean[0].value == 20 && mean[1].value == 60);
    sum.add(four);
    check("counted anew", sum.take(four)[0].value == 10);
    QList<Reading> heard = named(names(four));
    check("told and heard", heard.size() == 4 && fill(&heard, now(four, 5, "")) && heard[2].value == 8e9 && heard[2].high == 64e9 && std::isnan(heard[0].high) && heard[1].metric == "cpu.temp" && !fill(&heard, now({four[0]}, 5, "")));
    const QJsonObject few = basic(four, "", 5);
    check("the bar's few", few["cpu"].toDouble() == 10 && few["cpu_temp"].toDouble() == 50 && few["mem_all"].toDouble() == 64e9 && few["rx"].toDouble() == 100 && few["link"].toDouble() == 1000 && !few.contains("gpu"));
    const QJsonObject busiest = basic({{"Processor", "All of it", "load", 10, NAN, "cpu.pct"}, {"Processor", "Busiest thread", "load", 90, NAN, {}}}, "", 5);
    check("the busiest is not the whole", busiest["cpu"].toDouble() == 10 && busiest["cpu_top"].toDouble() == 90);
    const QJsonObject disks = basic({{"A", "Read", "rate", 100}, {"A", "Written", "rate", 5}, {"A", "Time with work", "load", 3}, {"B", "Read", "rate", 20}, {"B", "Written", "rate", 1}, {"B", "Time with work", "load", 97}, {"Waiting", "For a disk", "load", 12}}, "", 5);
    check("all the disks, and the busiest", disks["disk_read"].toDouble() == 120 && disks["disk_write"].toDouble() == 6 && disks["disk_busy"].toDouble() == 97 && disks["disk_busiest"] == "B" && disks["disk_wait"].toDouble() == 12 && !few.contains("disk_read"));
    Past past;
    for (int i = 0; i < 100; ++i) remember(&past, four, i, 50, 5);
    check("kept, five seconds apart and no older than asked", past.size() == 4 && past["Processor/All of it/load"].size() == 20);
    for (int i = 100; i < 300; ++i) remember(&past, four, i, 50, 5);
    check("the old ones go", past["Processor/All of it/load"].first().first > 180);
    const Past back = parsePast(pastOf(past, 280));
    check("brought back", back["Memory/Used/data"].size() == 4 && back["Memory/Used/data"].first().first == 280);
    psu::Raw raw;
    raw.model = "X"; raw.telemetry = {1, 255}; raw.flags = {0};
    const auto same = rawFrom(rawOf(raw, {7}, "", 5));
    check("the power supply's own words", same && same->model == "X" && same->telemetry == raw.telemetry && same->config == std::vector<uint8_t>{7} && !rawFrom(rawOf(raw, {}, "gone", 5)));
    check("metrics", metricOf({"RTX", "Core", "load"}, "RTX") == "gpu.util" && metricOf({"Graphics cable 2", "Wire 3", "amp"}, "") == "psu.c2.p3" && metricOf({"X", "y", "load"}, "").isEmpty() && fromMetric("ram.used_gb", 1) == 1073741824 && fromMetric("cpu.pct", 5) == 5);

    // ---- the hardware
    check("pcie", pcieSaid("32.0 GT/s PCIe", "16") == "PCIe 5.0 x16" && pcieSaid("Unknown", "63").isEmpty());
    const auto modules = parseModules("E: MEMORY_DEVICE_0_LOCATOR=A1\nE: MEMORY_DEVICE_0_PART_NUMBER=Unknown\nE: MEMORY_DEVICE_1_LOCATOR=A2\nE: MEMORY_DEVICE_1_SIZE=34359738368\nE: MEMORY_DEVICE_1_PART_NUMBER=X Y\nE: MEMORY_DEVICE_1_CONFIGURED_SPEED_MTS=6000\n");
    check("modules", modules.size() == 2 && modules[0]["part"].toString().isEmpty() && modules[1]["size"].toDouble() == 34359738368.0 && modules[1]["runs"].toInt() == 6000);
    const QByteArray edid = QByteArray::fromHex("00ffffffffffff0010ac46a2535338301f220104b5462878" "3b0321af4e3eb5250d5054a54b00714f8180a9c0d1c00101010101010101" "4dd000a0f0703e8030203500bb8b2100001a" "000000ff0048434b3559 5a330a2020202020" "000000fc004157333232355146 0a20202020" "000000fd0c30f0ffffea010a202020202020" "02c1" "020331b1527661605f5e5d3f2221201f131211" "0403020 1e305c301e60605016 34d02").leftJustified(384, 0);
    Screen e;
    check("a screen", parseEdid(edid, &e) && e.maker == "Dell" && e.name == "AW3225QF" && e.wide == 3840 && e.high == 2160 && e.hz == 240 && e.bits == 10 && e.year == 2024);
    check("its HDR", e.hdr && std::abs(e.nits - 427) < 2);
    check("not a screen", !parseEdid("nothing", &e));

    if (qEnvironmentVariableIsSet("BARCH_LOOK")) {          // what this machine says, to be read by a person
        Sources so;
        QElapsedTimer c;
        so.read(); QThread::sleep(1); c.start();
        const auto l = so.read();
        std::printf("%d readings in %lld ms\n", int(l.size()), c.elapsed());
        for (const Reading &r : l) if (r.device != "Threads" && r.device != "Cores") std::printf("%-28s %-40s %-6s %12.2f  %g\n", qPrintable(r.device), qPrintable(r.name), qPrintable(r.kind), r.value, r.high);
        c.restart();
        const QVariantList parts = inventory();
        std::printf("inventory in %lld ms\n", c.elapsed());
        for (const QVariant &v : parts) { const QVariantMap m = v.toMap(); std::printf("== %s: %s\n", qPrintable(m["title"].toString()), qPrintable(m["about"].toString())); for (const QVariant &r : m["rows"].toList()) { const QVariantMap x = r.toMap(); std::printf("  %s: %s %s\n", qPrintable(x["k"].toString()), qPrintable(x["v"].toString()), qPrintable(x["bad"].toString())); } }
    }

    if (!failed) std::printf("monitor: ok\n");
    return failed ? 1 : 0;
}
