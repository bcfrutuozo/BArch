#include "lightsd.h"

#include "lightsettings.h"

#include <QCoreApplication>
#include <QDebug>

#include <chrono>
#include <thread>
#include <utility>
#include <vector>

namespace {

struct Kind {
    uint16_t product;
    bool keyboard;
};
constexpr Kind kKinds[] = {{corsair::kKeyboard, true}, {corsair::kMouse, false}};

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

void Painter::paint(quint64 job, uint rgb, bool full) {
    if (job != wanted) return;
    const corsair::Rgb c{static_cast<uint8_t>(rgb >> 16), static_cast<uint8_t>(rgb >> 8), static_cast<uint8_t>(rgb)};
    std::vector<std::pair<bool, std::unique_ptr<hid::Device>>> open;
    for (const Kind &k : kKinds) {
        try {
            auto dev = corsair::open(k.product);
            if (!dev) continue;
            if (full) {
                if (k.keyboard) corsair::keyboardSoftware(*dev);
                else corsair::mouseSoftware(*dev, wheelBound);
            }
            open.emplace_back(k.keyboard, std::move(dev));
        } catch (const std::exception &e) {
            qWarning() << "lights:" << e.what();
            emit failed();
        }
    }
    // the mouse's side keypad only takes a color that keeps arriving: a second of frames
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    while (job == wanted && !open.empty() && std::chrono::steady_clock::now() < until) {
        try {
            for (auto &[keyboard, dev] : open) {
                if (keyboard) corsair::keyboardPaint(*dev, c);
                else corsair::mousePaint(*dev, c);
            }
        } catch (const std::exception &e) {
            qWarning() << "lights:" << e.what();          // unplugged half way
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(33));
    }
}

void Painter::release() {
    for (const Kind &k : kKinds) {
        try {
            if (const auto dev = corsair::open(k.product)) corsair::hardware(*dev);
        } catch (const std::exception &e) {
            qWarning() << "lights:" << e.what();
        }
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
    m_again.setInterval(2000);          // a device answers a moment after it shows up
    connect(&m_again, &QTimer::timeout, this, [this] { apply(true); });
    const auto look = [this] {
        watch();
        if (!m_follow.isActive()) m_follow.start();
    };
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, look);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, look);
    connect(&m_keyboard, &DeviceKeys::light, this, &LightsService::step);
    connect(m_painter, &Painter::failed, this, &LightsService::retry);
    for (const DeviceKeys *d : {&m_keyboard, &m_mouse}) connect(d, &DeviceKeys::failed, this, &LightsService::retry);

    watch();
    loadKeys();
    if (lightsettings::read()["control"].toBool()) apply(true);
    else QMetaObject::invokeMethod(qApp, &QCoreApplication::quit, Qt::QueuedConnection);
}

LightsService::~LightsService() {
    m_keyboard.end();
    m_mouse.end();
    ++m_painter->wanted;
    m_thread.quit();
    m_thread.wait();
}

// the files are replaced when written, which ends their watch: the folders' say so
void LightsService::watch() {
    for (const QString &p : {lightsettings::path(), themePath(), bindsettings::path()}) {
        const QFileInfo f(p);
        if (QFileInfo::exists(f.absolutePath()) && !m_watcher.directories().contains(f.absolutePath())) m_watcher.addPath(f.absolutePath());
        if (f.exists() && !m_watcher.files().contains(f.absoluteFilePath())) m_watcher.addPath(f.absoluteFilePath());
    }
}

void LightsService::follow() {
    const QJsonObject o = lightsettings::read();
    if (o.isEmpty()) return;          // half written, or gone: nothing to follow
    if (!o["control"].toBool()) {
        m_keyboard.end();
        m_mouse.end();
        ++m_painter->wanted;
        QMetaObject::invokeMethod(m_painter, &Painter::release, Qt::BlockingQueuedConnection);
        QCoreApplication::quit();
        return;
    }
    const bool tell = loadKeys();
    if (tell || target() != m_shown) apply(tell);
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
    const bool wheel = bindsettings::bound(config, corsair::button("mouse3"));
    m_engine.setConfig(std::move(config));
    return m_painter->wheelBound.exchange(wheel) != wheel;
}

// the steps the keyboard takes by itself
void LightsService::step() {
    const QJsonObject o = lightsettings::read();
    const bool on = o["enabled"].toBool(true);
    const int now = o["brightness"].toInt(100);
    int level = 100;
    for (const int l : {66, 33, 0})
        if (on && l < now) {
            level = l;
            break;
        }
    if (!lightsettings::merge({{"enabled", true}, {"brightness", level}})) qWarning() << "lights: could not write" << lightsettings::path();
    apply(false);
}

void LightsService::apply(bool full) {
    m_shown = target();
    m_keyboard.begin();
    m_mouse.begin();
    const quint64 job = ++m_painter->wanted;
    QMetaObject::invokeMethod(m_painter, [p = m_painter, job, rgb = m_shown, full] { p->paint(job, rgb, full); });
}

uint LightsService::target() const {
    const QJsonObject o = lightsettings::read();
    if (!o["enabled"].toBool(true)) return 0;
    const QString color = o["color"].toString("accent");
    uint rgb = 0xFFFFFF;
    const QJsonObject theme = lightsettings::readJson(themePath())["colors"].toObject();
    if (!parse(color, rgb) && !parse(theme[color].toString(), rgb)) parse(o["base"].toString(), rgb);
    const uint pct = static_cast<uint>(qBound(0, o["brightness"].toInt(100), 100));
    const auto dim = [pct](uint v) { return (v & 0xFF) * pct / 100; };
    return dim(rgb >> 16) << 16 | dim(rgb >> 8) << 8 | dim(rgb);
}
