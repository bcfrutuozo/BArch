#include "shapes.h"

#include <QFontMetricsF>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineF>
#include <QPainterPath>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace shot {

bool two(const QString &k) { return k == "arrow" || k == "line" || k == "rect" || k == "box" || k == "ellipse" || k == "hide" || k == "lens" || k == "light" || k == "ruler"; }
static bool open(const QString &k) { return k == "arrow" || k == "line" || k == "pen" || k == "marker" || k == "ruler"; }
static QRectF between(const Shape &s) { return QRectF(s.points.value(0), s.points.value(1)).normalized(); }
double unit(QSize p) { return std::max(1.0, std::max(p.width(), p.height()) / 1400.0); }

static QFont fontOf(const Shape &s) {
    QFont f("Noto Sans");
    f.setPixelSize(std::max(8, int(s.size * 6)));
    f.setBold(true);
    return f;
}
static double radius(const Shape &s) { return s.size * 4 + 4; }
constexpr double Nearer = 2.5;
static double glass(const Shape &s) { return s.size * 18 + 20; }          // of a lens
static QRectF textBox(const Shape &s) {
    const QFontMetricsF m(fontOf(s));
    const QRectF r = m.boundingRect(QRectF(0, 0, 1e5, 1e5), Qt::AlignLeft | Qt::AlignTop, s.text);
    return QRectF(s.points.value(0), r.size());
}

QRectF bounds(const Shape &s) {
    if (s.points.isEmpty()) return {};
    if (s.kind == "text") return textBox(s).adjusted(-2, -2, 2, 2);
    if (s.kind == "step") { const double r = radius(s); return {s.points[0].x() - r, s.points[0].y() - r, r * 2, r * 2}; }
    if (s.kind == "lens") {
        const double r = glass(s) + s.size, q = glass(s) / Nearer + s.size;
        const QPointF a = s.points[0], b = s.points.value(1, a);
        return QRectF(a.x() - q, a.y() - q, q * 2, q * 2).united({b.x() - r, b.y() - r, r * 2, r * 2});
    }
    QRectF r(s.points[0], QSizeF(0, 0));
    for (const QPointF &p : s.points) r = QRectF(QPointF(std::min(r.left(), p.x()), std::min(r.top(), p.y())), QPointF(std::max(r.right(), p.x()), std::max(r.bottom(), p.y())));
    const double m = s.kind == "hide" || s.kind == "box" || s.kind == "light" ? 0 : s.kind == "arrow" || s.kind == "ruler" ? s.size * 3 : s.kind == "marker" ? s.size * 2.5 : s.size;
    return r.adjusted(-m, -m, m, m);
}

static double away(QPointF p, QPointF a, QPointF b) {          // from the piece of line between them
    const QPointF d = b - a;
    const double l = QPointF::dotProduct(d, d);
    const double t = l > 0 ? std::clamp(QPointF::dotProduct(p - a, d) / l, 0.0, 1.0) : 0;
    return QLineF(p, a + d * t).length();
}
bool hit(const Shape &s, QPointF at, double slack) {
    if (!bounds(s).adjusted(-slack, -slack, slack, slack).contains(at)) return false;
    if (open(s.kind)) {
        const double near = slack + (s.kind == "marker" ? s.size * 2.5 : s.size / 2);
        if (s.points.size() == 1) return true;
        for (int i = 1; i < s.points.size(); ++i) if (away(at, s.points[i - 1], s.points[i]) <= near) return true;
        return false;
    }
    if (s.kind == "lens") return QLineF(at, s.points[0]).length() <= glass(s) / Nearer + slack || QLineF(at, s.points.value(1)).length() <= glass(s) + slack;
    if (s.kind == "rect" || s.kind == "light") { const double m = slack + s.size; const QRectF in = between(s).adjusted(m, m, -m, -m); return !in.isValid() || !in.contains(at); }          // by its edge
    if (s.kind == "ellipse") {
        const QRectF r = between(s);
        if (r.width() < 1 || r.height() < 1) return true;
        const QPointF c = r.center();
        const double k = std::hypot((at.x() - c.x()) / (r.width() / 2), (at.y() - c.y()) / (r.height() / 2)), m = (slack + s.size) / (std::min(r.width(), r.height()) / 2);
        return std::abs(k - 1) <= m;
    }
    return true;
}

QPointF straight(const QString &kind, QPointF from, QPointF to) {
    const QPointF d = to - from;
    if (kind == "arrow" || kind == "line" || kind == "ruler" || kind == "lens") {
        const double l = std::hypot(d.x(), d.y()), a = std::round(std::atan2(d.y(), d.x()) / (M_PI / 4)) * (M_PI / 4);
        return from + QPointF(std::cos(a) * l, std::sin(a) * l);
    }
    const double side = std::max(std::abs(d.x()), std::abs(d.y()));
    return from + QPointF(std::copysign(side, d.x()), std::copysign(side, d.y()));
}

// Big squares of one color each, so that letters cannot be worked out from them: never smaller than a line of text
static void hide(QPainter &p, const QImage &base, const QRectF &where) {
    const QRect r = where.toAlignedRect().intersected(base.rect());
    if (r.isEmpty()) return;
    const int block = std::max({10, int(14 * unit(base.size())), std::min(r.width(), r.height()) / 6});
    const QImage small = base.copy(r).convertToFormat(QImage::Format_RGB32).scaled(std::max(1, r.width() / block), std::max(1, r.height() / block), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const bool smooth = p.testRenderHint(QPainter::SmoothPixmapTransform);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(r, small);
    p.setRenderHint(QPainter::SmoothPixmapTransform, smooth);
}

// What is around the first point, larger, at the second. It looks at the picture with what is hidden already hidden
static void lens(QPainter &p, const QImage &base, const Shape &s, const QList<Shape> &all) {
    const double r = glass(s), q = r / Nearer;
    const QPointF from = s.points[0], at = s.points.value(1, from);
    const QRectF seen(from.x() - q, from.y() - q, q * 2, q * 2);
    const QRect part = seen.toAlignedRect().adjusted(-1, -1, 1, 1);
    QImage i(part.size(), QImage::Format_RGB32);
    i.fill(QColor("#202020"));
    {
        QPainter o(&i);
        o.translate(-part.topLeft());
        o.drawImage(part.topLeft(), base, part);
        for (const Shape &h : all) if ((h.kind == "hide" || h.kind == "box") && bounds(h).intersects(part)) paint(o, base, h);
    }
    const QPen edge(s.color, std::max(1.5, s.size * 0.7));
    const QLineF l(from, at);
    p.setPen(edge);
    if (l.length() > r + q) p.drawLine(l.pointAt(q / l.length()), l.pointAt(1 - r / l.length()));
    if (l.length() > 1) p.drawEllipse(from, q, q);
    p.save();
    QPainterPath round;
    round.addEllipse(at, r, r);
    p.setClipPath(round, Qt::IntersectClip);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRectF(at + (part.topLeft() - from) * Nearer, QSizeF(part.size()) * Nearer), i);
    p.restore();
    p.drawEllipse(at, r, r);
}
static void ruler(QPainter &p, const Shape &s) {          // its length is in the picture's own pixels
    const QLineF l(s.points[0], s.points.value(1));
    if (l.length() < 0.5) return;
    const QPointF n(-l.dy() / l.length() * s.size * 2.5, l.dx() / l.length() * s.size * 2.5);
    p.setPen(QPen(s.color, std::max(1.0, s.size * 0.5), Qt::SolidLine, Qt::FlatCap));
    p.drawLine(l);
    p.drawLine(l.p1() - n, l.p1() + n);
    p.drawLine(l.p2() - n, l.p2() + n);
    QFont f = fontOf(s);
    f.setPixelSize(std::max(9, int(s.size * 3.5)));
    const QString t = QString::number(qRound(l.length())) + " px";
    const QSizeF z = QFontMetricsF(f).boundingRect(t).size() + QSizeF(s.size * 3, s.size);
    const QRectF box(l.center() - QPointF(z.width(), z.height()) / 2, z);
    p.setPen(Qt::NoPen);
    p.setBrush(s.color);
    p.drawRoundedRect(box, s.size, s.size);
    p.setFont(f);
    p.setPen(s.color.lightnessF() > 0.65 ? Qt::black : Qt::white);
    p.drawText(box, Qt::AlignCenter, t);
}

void paint(QPainter &p, const QImage &base, const Shape &s, const QList<Shape> &all) {
    if (s.points.isEmpty()) return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPen pen(s.color, s.size, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    if (s.kind == "hide") hide(p, base, between(s));
    else if (s.kind == "lens") lens(p, base, s, all);
    else if (s.kind == "ruler") ruler(p, s);
    else if (s.kind == "line") p.drawLine(s.points[0], s.points.value(1));
    else if (s.kind == "rect") p.drawRoundedRect(between(s), s.size, s.size);
    else if (s.kind == "box") p.fillRect(between(s), s.color);
    else if (s.kind == "ellipse") p.drawEllipse(between(s));
    else if (s.kind == "arrow") {
        const QLineF l(s.points[0], s.points.value(1));
        if (l.length() > 0.5) {
            const double head = std::min(l.length(), s.size * 5);
            const QPointF u((l.dx()) / l.length(), l.dy() / l.length()), n(-u.y(), u.x()), neck = l.p2() - u * head;
            p.drawLine(l.p1(), l.p2() - u * head * 0.8);
            p.setBrush(s.color);
            p.setPen(QPen(s.color, s.size * 0.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolygon(QPolygonF{l.p2(), neck + n * head * 0.5, neck - n * head * 0.5});
        }
    } else if (s.kind == "pen" || s.kind == "marker") {
        QPainterPath path(s.points[0]);
        for (int i = 1; i + 1 < s.points.size(); ++i) path.quadTo(s.points[i], (s.points[i] + s.points[i + 1]) / 2);          // round, not from corner to corner
        path.lineTo(s.points.size() > 1 ? s.points.last() : s.points[0] + QPointF(0.01, 0));
        if (s.kind == "marker") {
            QColor c = s.color;          // seen on white and on a dark terminal alike
            c.setAlphaF(0.4);
            pen.setColor(c);
            pen.setWidthF(s.size * 5);
            pen.setCapStyle(Qt::FlatCap);
            p.setPen(pen);
        }
        p.drawPath(path);
    } else if (s.kind == "text") {
        const QRectF at = textBox(s);
        QPainterPath path;
        const QFontMetricsF m(fontOf(s));
        double y = at.top() + m.ascent();
        for (const QString &line : s.text.split('\n')) { path.addText(at.left(), y, fontOf(s), line); y += m.lineSpacing(); }
        const bool light = s.color.lightnessF() > 0.5;
        p.setPen(QPen(light ? QColor(0, 0, 0, 170) : QColor(255, 255, 255, 200), s.size * 0.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));          // readable over anything
        p.drawPath(path);
        p.fillPath(path, s.color);
    } else if (s.kind == "step") {
        const double r = radius(s);
        p.setPen(QPen(Qt::white, std::max(1.5, s.size * 0.5)));
        p.setBrush(s.color);
        p.drawEllipse(s.points[0], r, r);
        QFont f = fontOf(s);
        f.setPixelSize(std::max(8, int(r * 1.15)));
        p.setFont(f);
        p.setPen(s.color.lightnessF() > 0.65 ? Qt::black : Qt::white);
        p.drawText(QRectF(s.points[0].x() - r, s.points[0].y() - r, r * 2, r * 2), Qt::AlignCenter, QString::number(s.number));
    }
    p.restore();
}

void paintAll(QPainter &p, const QImage &base, const QList<Shape> &shapes, int except) {
    QPainterPath lit;
    lit.setFillRule(Qt::WindingFill);
    bool dark = false;
    for (const Shape &s : shapes) if (s.kind == "light") { dark = true; const double r = 6 * unit(base.size()); QPainterPath one; one.addRoundedRect(between(s), r, r); lit = lit.united(one); }
    if (dark) {          // one shade for all of the lights; what is drawn stays bright over it, and what is hidden goes under it
        for (int i = 0; i < shapes.size(); ++i) if (shapes[i].kind == "hide") paint(p, base, shapes[i]);
        QPainterPath all;
        all.addRect(base.rect());
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.fillPath(all.subtracted(lit), QColor(0, 0, 0, 150));
        p.restore();
    }
    for (int i = 0; i < shapes.size(); ++i) if (i != except && !(dark && shapes[i].kind == "hide")) paint(p, base, shapes[i], shapes);
}

QImage flat(const QImage &base, const QList<Shape> &shapes) {
    QImage out = base.convertToFormat(base.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
    QPainter p(&out);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    paintAll(p, base, shapes);
    return out;
}

QImage framed(const QImage &image, QColor from, QColor to) {
    const double u = unit(image.size());
    const int m = int(std::max(28.0, std::max(image.width(), image.height()) * 0.05));
    QImage out(image.width() + m * 2, image.height() + m * 2, QImage::Format_RGB32);
    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QLinearGradient g(0, 0, out.width(), out.height());
    g.setColorAt(0, from);
    g.setColorAt(1, to);
    p.fillRect(out.rect(), g);
    const QRectF at(m, m, image.width(), image.height());
    const double r = 12 * u;
    p.setPen(Qt::NoPen);
    for (int i = 12; i > 0; --i) { p.setBrush(QColor(0, 0, 0, 9)); p.drawRoundedRect(at.adjusted(-i * u, -i * u + 5 * u, i * u, i * u + 5 * u), r + i * u, r + i * u); }
    QPainterPath clip;
    clip.addRoundedRect(at, r, r);
    p.setClipPath(clip);
    p.drawImage(at, image);
    return out;
}

QString boxes(const QByteArray &clients, const QByteArray &monitors) {
    QSet<int> seen;
    for (const QJsonValue &v : QJsonDocument::fromJson(monitors).array()) {
        const int special = v["specialWorkspace"]["id"].toInt();
        seen << (special ? special : v["activeWorkspace"]["id"].toInt());
        if (special) seen << v["activeWorkspace"]["id"].toInt();
    }
    QStringList out;
    QList<QJsonValue> l;
    for (const QJsonValue &v : QJsonDocument::fromJson(clients).array()) if (v["mapped"].toBool() && !v["hidden"].toBool() && seen.contains(v["workspace"]["id"].toInt())) l << v;
    std::stable_sort(l.begin(), l.end(), [](const QJsonValue &a, const QJsonValue &b) { return a["focusHistoryID"].toInt() < b["focusHistoryID"].toInt(); });
    for (const QJsonValue &v : l) {
        const QJsonArray at = v["at"].toArray(), size = v["size"].toArray();
        if (size[0].toInt() < 2 || size[1].toInt() < 2) continue;
        out << QString("%1,%2 %3x%4 %5").arg(at[0].toInt()).arg(at[1].toInt()).arg(size[0].toInt()).arg(size[1].toInt()).arg(v["title"].toString().simplified().left(60));
    }
    return out.join('\n');
}

}  // namespace shot
