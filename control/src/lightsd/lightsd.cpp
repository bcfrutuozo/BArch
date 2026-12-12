#include "lightsd.h"

#include "lightsettings.h"
#include "nzxt.h"

#include <QCoreApplication>
#include <QDebug>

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

void Painter::paint(quint64 job, uint rgb, bool full) {
    if (job != wanted) return;
    const uint8_t r = static_cast<uint8_t>(rgb >> 16), g = static_cast<uint8_t>(rgb >> 8), b = static_cast<uint8_t>(rgb);
    try {
        if (const auto keyboard = nzxt::open()) nzxt::paint(*keyboard, {r, g, b});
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
}

// what keeps it in software mode, as the vendors' programs ping it
void Painter::check() {
    try {
        auto mouse = corsair::open();
        if (mouse && mouse->mouse && !corsair::inSoftware(*mouse)) emit lost();
    } catch (const std::exception &e) {
        qWarning() << "lights: mouse:" << e.what();
    }
}

// the keyboard has no way back to its own lighting: it keeps this color until unplugged or its lighting keys are used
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
    connect(&m_again, &QTimer::timeout, this, [this] { apply(true); });
    m_alive.setInterval(10000);
    connect(&m_alive, &QTimer::timeout, m_painter, &Painter::check);
    const auto look = [this] {
        watch();
        if (!m_follow.isActive()) m_follow.start();
    };
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, look);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, look);
    connect(m_painter, &Painter::failed, this, &LightsService::retry);
    connect(m_painter, &Painter::lost, this, &LightsService::devicesChanged);
    connect(&m_mouse, &DeviceKeys::failed, this, &LightsService::retry);
    connect(&m_mouse, &DeviceKeys::connection, this, &LightsService::devicesChanged);

    watch();
    loadKeys();
    if (lightsettings::read()["control"].toBool()) {
        apply(true);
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
        m_alive.stop();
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
