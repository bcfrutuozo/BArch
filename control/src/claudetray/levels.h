// The color of a level in the tray, as the bar's (Theme.levelColor in quickshell/theme/Theme.qml): green full, yellow half
// way, red from 15 % down, in the palette of the mode, which barch-theme writes to theme.json. Shared by barch-claude (what
// is left of the plan) and barch-inbox (the mouse's battery). Covered by tests/test_claude.cpp.
#pragma once
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPixmap>
#include <algorithm>

namespace levels {

struct Tones {
    QColor green, yellow, red;
    bool operator==(const Tones &) const = default;
};

// theme.json's, or Dracula's and Latte's without it
inline Tones tones(const QJsonObject &theme, bool dark) {
    const QJsonObject c = theme["colors"].toObject();
    const auto pick = [&](const char *name, const char *night, const char *day) {
        const QColor v(c[name].toString());
        return v.isValid() ? v : QColor(dark ? night : day);
    };
    return {pick("green", "#50fa7b", "#40a02b"), pick("yellow", "#f1fa8c", "#df8e1d"), pick("red", "#ff5555", "#d20f39")};
}

inline Tones read(bool dark) {
    QFile f(QDir::homePath() + "/.local/state/quickshell/theme.json");
    return tones(f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject{}, dark);
}

inline QColor mix(const QColor &a, const QColor &b, double t) {
    const auto at = [t](int x, int y) { return qRound(x + (y - x) * t); };
    return QColor(at(a.red(), b.red()), at(a.green(), b.green()), at(a.blue(), b.blue()));
}

inline QColor color(double level, const Tones &t) {
    const double l = std::clamp((level - 15) / 85, 0.0, 1.0);
    return l < 0.5 ? mix(t.red, t.yellow, l * 2) : mix(t.yellow, t.green, l * 2 - 1);
}

// a glyph of the Nerd Font in one color, with a small bolt at its lower right while charging
inline QIcon icon(char32_t glyph, const QColor &ink, bool bolt = false) {
    QIcon icon;
    for (int size : {16, 20, 24, 32, 40, 48, 64}) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::TextAntialiasing);
        QFont f("Symbols Nerd Font");
        f.setPixelSize(qRound(size * 0.92));
        p.setFont(f);
        p.setPen(ink);
        p.drawText(bolt ? pm.rect().translated(-qRound(size * 0.14), 0) : pm.rect(), Qt::AlignCenter, QString::fromUcs4(&glyph, 1));
        if (bolt) {
            const char32_t lightning = U'\U000F140B';
            f.setPixelSize(qRound(size * 0.6));
            p.setFont(f);
            p.drawText(QRectF(size * 0.5, size * 0.42, size * 0.56, size * 0.58), Qt::AlignCenter, QString::fromUcs4(&lightning, 1));
        }
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

}  // namespace levels
