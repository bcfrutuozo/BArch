#include "lightsd.h"

#include "dashboard.h"
#include "dashboardsettings.h"
#include "ene.h"
#include "lightsettings.h"
#include "mousestate.h"
#include "msi.h"
#include "nzxt.h"
#include "settingsync.h"
#include "smbus.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QProcess>

#include <chrono>
#include <thread>
#include <utility>
#include <vector>

namespace {

QString themePath() { return QDir::homePath() + "/.local/state/quickshell/theme.json"; }

// "#rrggbb" or "#aarrggbb" -> 0xrrggbb
bool parse(const QString &s, uint &rgb) {
    if (!s.startsWith('#') || (s.size() != 7 && s.size() != 9)) return false;
    bool ok = false;
    rgb = s.right(6).toUInt(&ok, 16);
    return ok;
}

}  // namespace

// ---------------------------------------------------------------- painting

// the keyboard and the mouse hold the color, at their own brightness. In the rainbow the keyboard is told nothing: it
// powers up in its own and keeps it until the first frame (after one, Fn + F1 on it or a replug brings it back)
void Painter::paint(quint64 job, effect::Look look, bool full) {
    if (job != wanted) return;
    const uint8_t r = look.hand.r, g = look.hand.g, b = look.hand.b;
    try {
        if (const auto keyboard = look.kind == effect::Kind::Rainbow ? nullptr : nzxt::open()) heard(nzxt::paint(*keyboard, {r, g, b}));
    } catch (const std::exception &e) {
        qWarning() << "lights: keyboard:" << e.what();
        emit failed();
    }
    if (job != wanted) return;
    try {
        auto mouse = corsair::open();
        if (!mouse || !mouse->mouse) return;          // asleep: it says so when it wakes up
        if (full) corsair::software(*mouse, bound);
        corsair::paint(*mouse, {r, g, b});
    } catch (const std::exception &e) {
        qWarning() << "lights: mouse:" << e.what();
        emit failed();
    }
    if (job != wanted) return;
    paintMachine(look, full);
}

void Painter::heard(bool answered) {
    if (answered) {
        if (std::exchange(m_silent, 0) > 1) qInfo() << "lights: the keyboard answers again";
        return;
    }
    if (++m_silent == 1) emit failed();          // it may be waking up: once more in a moment
    if (m_silent != 2) return;                   // said once
    qWarning() << "lights: the keyboard takes the color but does not answer: its lights are stuck until it is unplugged";
#ifndef Q_OS_WIN
    QProcess::startDetached(QDir::homePath() + "/.local/bin/barch", {"notify", "--app", "Lighting", "--", "The keyboard's lights are stuck",
                            "It no longer answers. Unplug it, wait five seconds and plug it in again: the color comes back by itself."});
#endif
}

// the board (and the cooler and fans on its headers), the fan hub, the graphics card, the memory
void Painter::paintMachine(const effect::Look &look, bool full) {
    try {
        if (const auto board = msi::openBoard()) msi::paintBoard(*board, look);
    } catch (const std::exception &e) {
        qWarning() << "lights: board:" << e.what();
        emit failed();
    }
    try {
        if (const auto hub = msi::openHub()) msi::paintHub(*hub, look, full);
    } catch (const std::exception &e) {
        qWarning() << "lights: fan hub:" << e.what();
        emit failed();
    }
    // the buses: a failure there is no device plugged in late, and says so once
    try {
        if (const auto gpu = smbus::asusGpu())
            if (const auto c = ene::probe(*gpu, ene::kGpuAddress)) ene::paint(*gpu, *c, look);
    } catch (const std::exception &e) {
        if (!m_gpuWarned) qWarning() << "lights: graphics card:" << e.what();
        m_gpuWarned = true;
    }
    try {
        if (const auto bus = smbus::dimms())
            for (uint8_t a = ene::kFirstDimm; a <= ene::kLastDimm; a++)
                if (const auto c = ene::probe(*bus, a)) ene::paint(*bus, *c, look);
    } catch (const std::exception &e) {
        if (!m_dimmsWarned) qWarning() << "lights: memory:" << e.what();
        m_dimmsWarned = true;
    }
}

// ---------------------------------------------------------------- the board's screen

namespace {

int64_t localSeconds() {
    const QDateTime now = QDateTime::currentDateTime();
    return now.toSecsSinceEpoch() + now.offsetFromUtc();
}

std::vector<uint8_t> items(const QJsonObject &cfg) {
    std::vector<uint8_t> out;
    for (const QJsonValue &v : cfg["items"].toArray()) out.push_back(static_cast<uint8_t>(v.toInt()));
    if (out.empty()) out = {dashboard::CpuTemp, dashboard::SystemTemp, dashboard::CpuFan, dashboard::CpuUsage, dashboard::GpuUsage, dashboard::RamUsage};
    return out;
}

}  // namespace

void Painter::screen(const QJsonObject &cfg) {
    if (leaving) return;
    screenMute = false;
    try {
        const auto dev = dashboard::open();
        if (!dev) return;
        const QString mode = cfg["mode"].toString("monitor");
        dashboard::send(*dev, dashboard::brightness(mode == "off" ? 0 : cfg["brightness"].toInt(100)));
        const QString upload = cfg["upload"].toString();
        const QString hash = cfg["uploadHash"].toString();
        if (!upload.isEmpty() && !hash.isEmpty() && hash != cfg["sent"].toString()) {
            QFile f(upload);
            const QByteArray data = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
            if (QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex() == hash.toLatin1()) {
                dashboard::upload(*dev, std::span(reinterpret_cast<const uint8_t *>(data.constData()), static_cast<size_t>(data.size())));
                dashboardsettings::merge({{"sent", hash}});
                qInfo() << "screen: video sent," << data.size() << "bytes";
            } else qWarning() << "screen: the video to send is not the one prepared";
        }
        if (mode == "clock") dashboard::send(*dev, dashboard::clock(cfg["clock"].toInt(0), cfg["hours24"].toBool(true), localSeconds()));
        else if (mode == "animation") dashboard::send(*dev, dashboard::animation(cfg["animation"].toInt(0)));
        else if (mode == "media") dashboard::send(*dev, dashboard::media());
        else if (mode == "monitor") {
            const auto list = items(cfg);
            dashboard::send(*dev, dashboard::monitor(cfg["style"].toInt(1), list));
        }
    } catch (const std::exception &e) {
        qWarning() << "screen:" << e.what();
        screenMute = true;
        emit screenFailed();
    }
}

void Painter::feedScreen() {
    if (!m_load) m_load = std::make_unique<SysLoad>();
    const auto usage = m_load->sample();
    if (!leaving && !screenMute) try {
        if (const auto dev = dashboard::open()) dashboard::send(*dev, dashboard::feed(usage));
    } catch (const std::exception &e) {
        qWarning() << "screen:" << e.what() << "(left alone until it is plugged in again, the machine wakes or something new is sent)";
        screenMute = true;
    }
    feeding = false;
}

void Painter::screenTime(bool hours24) {
    if (leaving || screenMute) return;
    try {
        if (const auto dev = dashboard::open()) dashboard::send(*dev, dashboard::clockTime(hours24, localSeconds()));
    } catch (const std::exception &e) {
        qWarning() << "screen:" << e.what();
    }
}

void Painter::screenClock(int style, bool hours24) {
    if (screenMute) return;
    try {
        if (const auto dev = dashboard::open()) dashboard::send(*dev, dashboard::clock(style, hours24, localSeconds()));
    } catch (const std::exception &e) {
        qWarning() << "screen:" << e.what();
    }
}

// what keeps it in software mode, as the vendors' programs ping it; the battery is read along (mousestate.h)
void Painter::check() {
    checking = false;          // one asked for while this one runs is another
    const auto wait = waiting.load();
    mousestate::State now;
    now.at = QDateTime::currentSecsSinceEpoch();
    try {
        auto mouse = corsair::open();
        if (mouse) now.link = !mouse->mouse ? "asleep" : mouse->receiver() ? "receiver" : "cable";
        if (mouse && mouse->mouse) {
            if (wait == mousestate::Wait::Nothing && !corsair::inSoftware(*mouse)) emit lost();
            now.battery = corsair::battery(*mouse);
        }
    } catch (const std::exception &e) {
        if (wait == mousestate::Wait::Nothing) qWarning() << "lights: mouse:" << e.what();
        return;          // nothing learned: what was written ages
    }
    if (wait != waiting || !mousestate::expected(wait, now)) return;          // it changed meanwhile, or has not settled
    if (wait != mousestate::Wait::Nothing) emit answered();
    if (!rewrite.exchange(false) && !mousestate::due(m_mouseState, now)) return;
    if (mousestate::write(now)) m_mouseState = now;
    else qWarning() << "lights: could not write" << mousestate::path();
}

// the paint queued behind it puts the color back
void Painter::flash(effect::Rgb c, int times, bool keys) {
    try {
        const auto keyboard = keys ? nzxt::open() : nullptr;
        auto mouse = corsair::open();
        const auto show = [&](effect::Rgb v) {
            if (keyboard) nzxt::paint(*keyboard, {v.r, v.g, v.b});
            if (mouse && mouse->mouse) corsair::paint(*mouse, {v.r, v.g, v.b});
        };
        for (int i = 0; i < times; i++) {
            show(c);
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            show({});
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
    } catch (const std::exception &e) {
        qWarning() << "lights: flash:" << e.what();
    }
}

// the keyboard has no way back to its own lighting: it keeps this color until unplugged or its lighting keys are used (Fn + F1),
// and the board, the fan hub, the card and the memory keep it until the machine is powered off (nothing was saved)
void Painter::release() {
    try {
        if (auto mouse = corsair::open()) corsair::hardware(*mouse);
    } catch (const std::exception &e) {
        qWarning() << "lights: mouse:" << e.what();
    }
}

// ---------------------------------------------------------------- service

LightsService::LightsService(QObject *parent) : QObject(parent), m_painter(new Painter) {
    m_painter->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_painter, &QObject::deleteLater);
    m_thread.start();

    m_follow.setSingleShot(true);
    m_follow.setInterval(30);
    connect(&m_follow, &QTimer::timeout, this, &LightsService::follow);
    m_again.setSingleShot(true);
    m_again.setInterval(3000);          // a device answers a moment after it shows up, the mouse a while after it wakes
    connect(&m_again, &QTimer::timeout, this, [this] {
        if (std::exchange(m_tellScreen, false)) m_screen.reset();          // a device came or the machine woke: the screen is told again too
        apply(true);
        applyScreen();
    });
    m_alive.setInterval(10000);
    const auto check = [this] {
        if (!m_painter->checking.exchange(true)) QMetaObject::invokeMethod(m_painter, &Painter::check);
    };
    connect(&m_alive, &QTimer::timeout, this, check);
    m_ask.setInterval(200);
    connect(&m_ask, &QTimer::timeout, this, [this, check] {
        if (QDateTime::currentMSecsSinceEpoch() >= m_askUntil) {          // it is off, or asleep: whatever it says now
            m_ask.stop();
            m_painter->waiting = mousestate::Wait::Nothing;
        }
        check();
    });
    connect(m_painter, &Painter::answered, this, [this] {
        if (!m_ask.isActive()) return;
        m_ask.stop();
        m_painter->waiting = mousestate::Wait::Nothing;
        m_mouse.end();          // it listened to the way the mouse left
        apply(true);            // it answers: its lights and buttons now, not at m_again
    });
    m_screenFeed.setInterval(1000);
    m_screenFeed.setTimerType(Qt::CoarseTimer);
    connect(&m_screenFeed, &QTimer::timeout, this, [this] {
        if (!m_painter->screenMute && !m_painter->feeding.exchange(true)) QMetaObject::invokeMethod(m_painter, &Painter::feedScreen);
    });
    m_screenClock.setInterval(60000);
    connect(&m_screenClock, &QTimer::timeout, this, [this] {
        QMetaObject::invokeMethod(m_painter, [p = m_painter, h = m_screen.value_or(QJsonObject())["hours24"].toBool(true)] { p->screenTime(h); });
    });
    const auto look = [this] {
        watch();
        if (!m_follow.isActive()) m_follow.start();
    };
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, look);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, look);
    connect(m_painter, &Painter::failed, this, &LightsService::retry);
    connect(m_painter, &Painter::screenFailed, this, [this] {
        m_tellScreen = true;
        retry();
    });
    connect(m_painter, &Painter::lost, this, &LightsService::mouseChanged);
    connect(&m_mouse, &DeviceKeys::failed, this, &LightsService::retry);
    connect(&m_mouse, &DeviceKeys::connection, this, &LightsService::mouseChanged);

    settingsync::run();          // what was changed on the other system, before anything is read
    watch();
    loadKeys();
    if (lightsettings::read()["control"].toBool()) {
        apply(true);
        applyScreen();
        m_alive.start();
    }
    else QMetaObject::invokeMethod(qApp, &QCoreApplication::quit, Qt::QueuedConnection);
}

LightsService::~LightsService() {
    m_mouse.end();
    ++m_painter->wanted;
    m_thread.quit();
    m_thread.wait();
}

// the files are replaced when written, which ends their watch: the folders' say so
void LightsService::watch() {
    for (const QString &p : QStringList{themePath()} + settingsync::files(QDir::homePath())) {
        const QFileInfo f(p);
        if (QFileInfo::exists(f.absolutePath()) && !m_watcher.directories().contains(f.absolutePath())) m_watcher.addPath(f.absolutePath());
        if (f.exists() && !m_watcher.files().contains(f.absoluteFilePath())) m_watcher.addPath(f.absoluteFilePath());
    }
}

void LightsService::follow() {
    settingsync::run();
    const QJsonObject o = lightsettings::read();
    if (o.isEmpty()) return;          // half written, or gone: nothing to follow
    if (!o["control"].toBool()) {
        leave();
        QCoreApplication::quit();
        return;
    }
    const bool tell = loadKeys();
    if (tell || target() != m_shown) apply(tell);
    applyScreen();
    flash(lightsettings::readJson(lightsettings::flashPath()));
}

// only when what it shows changed (or the screen was away): every command is a few USB reports, never a file but
// the video Bruno sent
void LightsService::applyScreen() {
    const QJsonObject cfg = dashboardsettings::read();
    QJsonObject shown = cfg;
    shown.remove("sent");          // the service's own note
    if (m_screen && shown == *m_screen) return;
    m_screen = shown;
    const QString mode = cfg["mode"].toString("monitor");
    if (mode == "monitor") m_screenFeed.start();
    else m_screenFeed.stop();
    if (mode == "clock") m_screenClock.start();
    else m_screenClock.stop();
    QMetaObject::invokeMethod(m_painter, [p = m_painter, cfg] { p->screen(cfg); });
}

void LightsService::mouseChanged() {
    m_retries = 0;
    m_again.start();
    if (!m_ask.isActive()) await(mousestate::Wait::Awake, 3000);
}

void LightsService::mouseCable(bool in) {
    if (m_cable == in) return;          // each of its interfaces says so
    m_cable = in;
    if (!m_alive.isActive()) return;          // the lights are being given back
    m_painter->waiting = in ? mousestate::Wait::Cable : mousestate::Wait::Receiver;
    m_painter->rewrite = true;
    // the way it is plugged in is known now, the level once it answers
    mousestate::write({in ? "cable" : "receiver", -1, QDateTime::currentSecsSinceEpoch()});
    m_retries = 0;
    m_again.start();
    await(m_painter->waiting, 10000);
}

void LightsService::await(mousestate::Wait w, int ms) {
    m_painter->waiting = w;
    m_askUntil = QDateTime::currentMSecsSinceEpoch() + ms;
    m_ask.start();
}

void LightsService::farewell() {
    m_screenFeed.stop();
    m_screenClock.stop();
    m_screen.reset();          // told again on waking
    const QJsonObject cfg = dashboardsettings::read();
    if (cfg["mode"].toString("monitor") != "monitor") return;          // a clock, an animation or a video tell nothing stale
    const int style = cfg["clock"].toInt(0);
    const bool hours24 = cfg["hours24"].toBool(true);
    QMetaObject::invokeMethod(m_painter, [p = m_painter, style, hours24] { p->screenClock(style, hours24); }, Qt::BlockingQueuedConnection);
}

void LightsService::leave() {
    m_alive.stop();
    m_ask.stop();
    m_screenFeed.stop();
    m_screenClock.stop();
    m_again.stop();
    m_mouse.end();
    m_painter->leaving = true;
    ++m_painter->wanted;
    QMetaObject::invokeMethod(m_painter, &Painter::release, Qt::BlockingQueuedConnection);
}

// rgb-flash.json, `barch rgb flash`: {color, times, at}. An old one is not played
void LightsService::flash(const QJsonObject &o) {
    const double at = o["at"].toDouble();
    if (at <= m_flashed || static_cast<double>(QDateTime::currentMSecsSinceEpoch()) / 1000 - at > 5) return;
    m_flashed = at;
    uint rgb = 0;
    if (!parse(o["color"].toString(), rgb)) return;
    const effect::Rgb c = effect::lit({static_cast<uint8_t>(rgb >> 16), static_cast<uint8_t>(rgb >> 8), static_cast<uint8_t>(rgb)});
    const bool keys = target().kind != effect::Kind::Rainbow;          // a frame would end the keyboard's own
    QMetaObject::invokeMethod(m_painter, [p = m_painter, c, keys, times = qBound(1, o["times"].toInt(3), 20)] { p->flash(c, times, keys); });
    apply(false);
}

void LightsService::retry() {
    if (m_retries++ < 5) m_again.start();
}

bool LightsService::loadKeys() {
    QJsonObject o;
    if (QFile f(bindsettings::path()); f.open(QIODevice::ReadOnly)) {
        const auto doc = QJsonDocument::fromJson(f.readAll());
        if (!doc.isObject()) return false;          // half written: what is in use stays
        o = doc.object();
    }
    if (o == m_binds) return false;
    m_binds = o;
    auto config = bindsettings::parse(o);
    uint32_t bound = 0;
    for (const char *name : {"mouse3", "dpiup"}) {
        const int b = corsair::button(name);
        if (bindsettings::bound(config, b)) bound |= 1u << corsair::kButtons[static_cast<size_t>(b)].bit;
    }
    m_engine.setConfig(std::move(config));
    m_mouse.ours = corsair::kSideBits | bound;
    return m_painter->bound.exchange(bound) != bound;
}

void LightsService::apply(bool full) {
    m_shown = target();
    m_mouse.begin();
    const quint64 job = ++m_painter->wanted;
    QMetaObject::invokeMethod(m_painter, [p = m_painter, job, look = m_shown, full] { p->paint(job, look, full); });
}

// rgb.json: the color (a tone of the theme or #rrggbb), the effect (effect.h: static or the rainbow; anything else is
// static), the rainbow's speed 1..5 and the brightness, which scales the color; peripherals, the keyboard's and the
// mouse's brightness of the same tone (effect::toned). The color is a screen's: effect::lit makes it the LEDs'
effect::Look LightsService::target() const {
    const QJsonObject o = lightsettings::read();
    if (!o["enabled"].toBool(true)) return {};
    const QJsonObject theme = lightsettings::readJson(themePath())["colors"].toObject();
    const int pct = qBound(0, o["brightness"].toInt(100), 100);
    uint rgb = 0xFFFFFF;
    if (const QString color = o["color"].toString("accent"); !parse(color, rgb) && !parse(theme[color].toString(), rgb))
        parse(o["base"].toString(), rgb);
    const effect::Rgb full = effect::lit({static_cast<uint8_t>(rgb >> 16), static_cast<uint8_t>(rgb >> 8), static_cast<uint8_t>(rgb)});
    const auto dim = [pct](uint8_t v) { return static_cast<uint8_t>(v * pct / 100); };
    effect::Look look;
    look.a = {dim(full.r), dim(full.g), dim(full.b)};
    look.kind = effect::parse(o["effect"].toString("static").toStdString()).value_or(effect::Kind::Static);
    look.speed = qBound(1, o["speed"].toInt(1), 5);
    look.brightness = pct;
    if (look.kind == effect::Kind::Static) look = effect::held(look.a);          // nothing else to compare
    look.hand = effect::toned(full, o["peripherals"].toInt(100));
    return look;
}
