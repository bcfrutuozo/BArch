// The UPS in the tray, as the bar shows it (quickshell/ups/UpsIcon.qml): a small tower in the color of its charge, a bolt while it
// charges, a cut plug on battery, a battery with an exclamation mark when it asks for a new one; gray when it stopped
// answering. Read from what agent/ups.py keeps (run by barch-reportd): ~/.local/state/barch/ups.json.
#pragma once
#include "levels.h"

#include <QStringList>
#include <cmath>

namespace upsicon {

constexpr double kStaleS = 45;          // agent/ups.py's STALE_S

inline QJsonObject read() {
    QFile f(QDir::homePath() + "/.local/state/barch/ups.json");
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject{};
}
inline bool answers(const QJsonObject &s, double now) { return s["ok"].toBool() && now - s["at"].toDouble() <= kStaleS; }

inline QString tooltip(const QJsonObject &s, double now) {
    if (!answers(s, now)) return "UPS: not answering";
    const auto n = [&](const char *k) { return QString::number(std::lround(s[k].toDouble())); };
    QStringList lines{QString("UPS: %1, %2%").arg(s["on_battery"].toBool() ? "on battery" : s["charging"].toBool() ? "charging" : "on mains", n("charge")),
                      QString("Load %1%, mains %2 V").arg(n("load_pct"), n("mains_v"))};
    if (s["replace"].toBool()) lines << "It asks for a new battery";
    return lines.join('\n');
}

inline QColor ink(const QJsonObject &s, double now, const levels::Tones &t) {
    if (!answers(s, now)) return QColor("#8a8a93");
    if (s["replace"].toBool() || (s["on_battery"].toBool() && s["low"].toBool())) return t.red;
    return levels::color(s["charge"].toDouble(), t);
}

inline QIcon icon(const QJsonObject &s, double now, const levels::Tones &t) {
    const QColor c = ink(s, now, t);
    const bool ok = answers(s, now), battery = ok && s["on_battery"].toBool(), charging = ok && s["charging"].toBool();
    if (ok && s["replace"].toBool()) return levels::icon(U'\U000F10CC', c);
    const char32_t mode = battery ? U'\U000F06A6' : charging ? U'\U000F140B' : 0;
    QIcon icon;
    for (int size : {16, 20, 24, 32, 40, 48, 64}) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
        const double h = size * 0.9, w = size * 0.66, line = std::max(1.5, size * 0.1);
        const double x = mode ? 0 : (size - w) / 2, y = (size - h) / 2;
        p.setPen(QPen(c, line));
        p.drawRoundedRect(QRectF(x + line / 2, y + line / 2, w - line, h - line), size * 0.12, size * 0.12);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawRect(QRectF(x + w * 0.27, y + h * 0.25, w * 0.46, h * 0.2));          // its display, and the button under it
        p.drawEllipse(QRectF(x + w * 0.38, y + h * 0.6, w * 0.24, w * 0.24));
        if (mode) {
            QFont f("Symbols Nerd Font");
            f.setPixelSize(qRound(size * 0.58));
            p.setFont(f);
            const QRectF at(size * 0.48, size * 0.42, size * 0.56, size * 0.58);
            p.setCompositionMode(QPainter::CompositionMode_Clear);
            p.drawEllipse(at.adjusted(size * 0.03, 0, 0, 0));
            p.setCompositionMode(QPainter::CompositionMode_SourceOver);
            p.setPen(c);
            p.drawText(at, Qt::AlignCenter, QString::fromUcs4(&mode, 1));
        }
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

}  // namespace upsicon
