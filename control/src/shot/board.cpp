#include "board.h"
#include "background.h"
#include "picture.h"
#include "sys.h"

#include <QClipboard>
#include <QCursor>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QPainterPath>
#include <QJSEngine>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QtQml>

namespace shot {

Board::Board(QQuickItem *parent) : QQuickPaintedItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton | Qt::MiddleButton);
    setAcceptHoverEvents(true);
    setAntialiasing(true);
    connect(this, &QObject::destroyed, this, [g = m_gone] { *g = true; });
}

// ---- where it is in the window: whole and never larger than it is, or as near as was asked
double Board::dpr() const { return window() ? window()->effectiveDevicePixelRatio() : 1; }
double Board::scaled() const {
    if (!ready() || width() < 1) return 1;
    if (m_zoom > 0) return m_zoom / dpr();
    return std::min({1 / dpr(), (width() - 24) / m_now.base.width(), (height() - 24) / m_now.base.height()});
}
QPointF Board::corner() const { const double s = scaled(); return {std::round((width() - m_now.base.width() * s) / 2 + m_pan.x()), std::round((height() - m_now.base.height() * s) / 2 + m_pan.y())}; }
void Board::hold() {
    const double s = scaled(), x = std::max(0.0, (m_now.base.width() * s - width()) / 2 + 24), y = std::max(0.0, (m_now.base.height() * s - height()) / 2 + 24);
    m_pan = m_zoom > 0 ? QPointF(std::clamp(m_pan.x(), -x, x), std::clamp(m_pan.y(), -y, y)) : QPointF();
}
void Board::nearerAt(QPointF at, double to) {
    if (!ready()) return;
    const QPointF there = toPicture(at);
    m_zoom = 0;
    const double whole = zoom();
    m_zoom = to <= whole * 1.001 ? 0 : std::min(to, 16.0);
    if (m_zoom > 0) { m_pan = {}; m_pan = at - (corner() + there * scaled()); }          // what is under the pointer stays there
    hold();
    stale();
    emit geometry(); emit cropChanged();
}
void Board::nearer(double by) { nearerAt(contains(m_over) ? m_over : QPointF(width() / 2, height() / 2), zoom() * by); }
void Board::setZoom(double z) { nearerAt(QPointF(width() / 2, height() / 2), z); }
void Board::wheelEvent(QWheelEvent *e) {
    if (e->modifiers() & Qt::ControlModifier) { nearerAt(e->position(), zoom() * std::pow(1.0015, e->angleDelta().y())); return; }
    if (m_zoom <= 0) return;
    QPointF d = e->pixelDelta().isNull() ? QPointF(e->angleDelta()) * 0.7 : QPointF(e->pixelDelta());
    if (e->modifiers() & Qt::ShiftModifier) d = {d.y(), d.x()};
    m_pan += d;
    hold();
    update();
    emit geometry(); emit cropChanged();
}
void Board::geometryChange(const QRectF &now, const QRectF &before) { QQuickPaintedItem::geometryChange(now, before); hold(); m_cache = {}; emit geometry(); emit cropChanged(); }

void Board::setPath(const QString &path) {
    if (m_path == path) return;
    m_path = path;
    m_now = {};
    m_undo.clear(); m_redo.clear();
    m_step = m_kept = m_steps = 0;
    m_selected = -1;
    m_drawing.reset();
    m_crop = {};
    m_failed = false;
    m_zoom = 0;
    m_pan = {};
    stale();
    emit pathChanged(); emit pictureChanged(); emit edited(); emit cropChanged();
    if (path.isEmpty()) return;
    files::pool()->start([this, gone = m_gone, path] {
        const QImage i = picture::load(path);
        QMetaObject::invokeMethod(qApp, [this, gone, path, i] {
            if (*gone || path != m_path) return;
            m_now.base = i;
            m_failed = i.isNull();
            stale();
            emit pictureChanged(); emit geometry();
        }, Qt::QueuedConnection);
    });
}

// ---- painting
void Board::paint(QPainter *p) {
    if (!ready()) return;
    const double s = scaled(), dpr = p->device()->devicePixelRatioF();
    const QPointF c = corner();
    const bool near = s * dpr > 1.001;          // its own pixels are seen then: no need to keep it larger than it is
    const QSize size = near ? m_now.base.size() : (QSizeF(m_now.base.size()) * s * dpr).toSize();
    const auto light = [](const Shape &o) { return o.kind == "light"; };
    // the shade is one for every light: with one being drawn or moved, everything is painted again
    const bool shade = m_drawing ? light(*m_drawing) : m_selected >= 0 && light(m_now.shapes[m_selected]);
    if (shade != m_plain) { m_plain = shade; m_cache = {}; }
    if (m_cache.size() != size) {          // the picture and what is finished; the selected one moves over it
        m_cache = m_now.base.size() == size ? m_now.base.convertToFormat(QImage::Format_ARGB32_Premultiplied) : m_now.base.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QPainter q(&m_cache);
        q.scale(double(size.width()) / m_now.base.width(), double(size.height()) / m_now.base.height());
        QList<Shape> l = m_now.shapes;
        if (m_editing >= 0) l.removeAt(m_editing);
        if (!shade) shot::paintAll(q, m_now.base, l, m_editing >= 0 ? -1 : m_selected);
    }
    p->setRenderHint(QPainter::SmoothPixmapTransform, !near);
    p->drawImage(QRectF(c, QSizeF(m_now.base.size()) * s), m_cache);
    p->save();
    p->translate(c);
    p->scale(s, s);
    p->setClipRect(QRectF(m_now.base.rect()));          // as it goes out
    if (shade) { QList<Shape> l = m_now.shapes; if (m_drawing) l << *m_drawing; shot::paintAll(*p, m_now.base, l); }
    else {
        if (m_selected >= 0 && m_selected != m_editing) shot::paint(*p, m_now.base, m_now.shapes[m_selected], m_now.shapes);
        if (m_drawing) shot::paint(*p, m_now.base, *m_drawing, m_now.shapes);
    }
    p->restore();
    if (m_selected >= 0) {
        p->setRenderHint(QPainter::Antialiasing);
        const QRectF b = shot::bounds(m_now.shapes[m_selected]);
        p->setBrush(Qt::NoBrush);
        if (!two(m_now.shapes[m_selected].kind)) { p->setPen(QPen(QColor(255, 255, 255, 200), 1, Qt::DashLine)); p->drawRect(QRectF(c + b.topLeft() * s, b.size() * s)); }
        p->setPen(QPen(Qt::white, 2));
        p->setBrush(QColor("#5b8dff"));
        for (const QPointF &h : handles()) p->drawEllipse(c + h * s, 5, 5);
    }
    if (!m_crop.isEmpty()) {
        const QRectF all(c, QSizeF(m_now.base.size()) * s), r = crop();
        QPainterPath dark;
        dark.addRect(all);
        QPainterPath hole;
        hole.addRect(r);
        p->fillPath(dark.subtracted(hole), QColor(0, 0, 0, 150));
        p->setPen(QPen(Qt::white, 1));
        p->setBrush(Qt::NoBrush);
        p->drawRect(r);
    }
    if (m_tool == "pick") loupe(p);
}
void Board::loupe(QPainter *p) const {          // the pixels around the pointer, and the color of the one under it
    const QPointF in = toPicture(m_over);
    const QPoint at(int(std::floor(in.x())), int(std::floor(in.y())));
    if (!contains(m_over) || !m_now.base.rect().contains(at)) return;
    constexpr int n = 7, cell = 10, side = (n * 2 + 1) * cell;
    QPointF o = m_over + QPointF(22, 22);
    if (o.x() + side > width()) o.setX(m_over.x() - 22 - side);
    if (o.y() + side + 26 > height()) o.setY(m_over.y() - 48 - side);
    QImage part(n * 2 + 1, n * 2 + 1, QImage::Format_RGB32);
    part.fill(QColor("#202020"));
    { QPainter q(&part); q.drawImage(QPoint(0, 0), m_now.base, QRect(at - QPoint(n, n), part.size())); }
    p->setRenderHint(QPainter::SmoothPixmapTransform, false);
    p->setRenderHint(QPainter::Antialiasing, false);
    p->drawImage(QRectF(o, QSizeF(side, side)), part);
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(Qt::black, 3));
    p->drawRect(QRectF(o + QPointF(n * cell, n * cell), QSizeF(cell, cell)));
    p->setPen(QPen(Qt::white, 1));
    p->drawRect(QRectF(o + QPointF(n * cell, n * cell), QSizeF(cell, cell)));
    p->drawRect(QRectF(o, QSizeF(side, side + 26)));
    const QColor c = m_now.base.pixelColor(at);
    p->fillRect(QRectF(o + QPointF(1, side), QSizeF(side - 1, 25)), c);
    QFont f("Monaspace Neon");
    f.setPixelSize(13);
    p->setFont(f);
    p->setPen(c.lightnessF() > 0.55 ? Qt::black : Qt::white);
    p->drawText(QRectF(o + QPointF(0, side), QSizeF(side, 26)), Qt::AlignCenter, c.name().toUpper());
}
QRectF Board::crop() const { return m_crop.isEmpty() ? QRectF() : QRectF(corner() + m_crop.topLeft() * scaled(), m_crop.size() * scaled()); }

// ---- what is under the pointer
QList<QPointF> Board::handles() const {
    if (m_selected < 0) return {};
    const Shape &s = m_now.shapes[m_selected];
    if (!two(s.kind) || s.points.size() < 2) return {};
    if (s.kind == "arrow" || s.kind == "line" || s.kind == "ruler" || s.kind == "lens") return s.points;
    return {s.points[0], s.points[1], {s.points[0].x(), s.points[1].y()}, {s.points[1].x(), s.points[0].y()}};
}
int Board::handleAt(QPointF at) const {
    const auto l = handles();
    for (int i = 0; i < l.size(); ++i) if (QLineF(l[i], at).length() * scaled() < 10) return i;
    return -1;
}
int Board::under(QPointF at) const {
    for (int i = int(m_now.shapes.size()) - 1; i >= 0; --i) if (hit(m_now.shapes[i], at, 6 / scaled())) return i;
    return -1;
}
void Board::hoverMoveEvent(QHoverEvent *e) {
    m_over = e->position();
    if (m_tool == "pick") update();
    const QPointF at = toPicture(e->position());
    setCursor(handleAt(at) >= 0 ? Qt::CrossCursor : m_tool.isEmpty() ? (under(at) >= 0 ? Qt::SizeAllCursor : Qt::ArrowCursor) : m_tool == "text" ? Qt::IBeamCursor : Qt::CrossCursor);
}

// ---- drawing
void Board::remember() {
    m_undo << m_now;
    if (m_undo.size() > 100) m_undo.removeFirst();
    m_redo.clear();
    m_now.step = m_step = ++m_steps;
}
void Board::mousePressEvent(QMouseEvent *e) {
    forceActiveFocus();
    if (!ready()) return;
    if (e->button() == Qt::MiddleButton) { m_dragging = true; m_last = e->position(); setCursor(Qt::ClosedHandCursor); return; }
    const QPointF at = toPicture(e->position());
    if (m_tool == "pick") {
        const QPoint i(int(std::floor(at.x())), int(std::floor(at.y())));
        if (!m_now.base.rect().contains(i)) return;
        const QColor c = m_now.base.pixelColor(i);
        QGuiApplication::clipboard()->setText(c.name().toUpper());
        emit picked(c);
        return;
    }
    m_from = m_last = at;
    m_held = true;
    m_moved = false;
    m_handle = handleAt(at);
    if (m_handle >= 0) return;
    if (m_tool.isEmpty()) { const int was = m_selected; m_selected = under(at); if (was != m_selected) { stale(); emit edited(); } return; }
    if (m_selected >= 0) { m_selected = -1; stale(); emit edited(); }
    if (m_tool == "crop") { m_crop = {}; emit cropChanged(); update(); return; }
    if (m_tool == "text") return;          // when let go
    m_drawing = std::make_unique<Shape>(Shape{m_tool, {at}, m_color, width_(), {}, 0});
    if (m_tool == "step") {
        for (const Shape &s : std::as_const(m_now.shapes)) if (s.kind == "step") m_drawing->number = std::max(m_drawing->number, s.number);
        ++m_drawing->number;
    } else if (two(m_tool)) m_drawing->points << at;
    update();
}
void Board::mouseMoveEvent(QMouseEvent *e) {
    if (m_dragging) { m_pan += e->position() - m_last; m_last = e->position(); hold(); update(); emit geometry(); emit cropChanged(); return; }
    if (!m_held) return;
    QPointF at = toPicture(e->position());
    const bool shift = e->modifiers() & Qt::ShiftModifier;
    if (!m_moved && QLineF(m_from, at).length() * scaled() < 3) return;
    if (!m_moved && !m_drawing && m_selected >= 0) remember();
    m_moved = true;
    if (m_handle >= 0) {
        Shape &s = m_now.shapes[m_selected];
        if (m_handle < 2) s.points[m_handle] = shift ? straight(s.kind, s.points[1 - m_handle], at) : at;
        else if (m_handle == 2) { s.points[0].setX(at.x()); s.points[1].setY(at.y()); }
        else { s.points[1].setX(at.x()); s.points[0].setY(at.y()); }
    } else if (m_drawing) {
        if (two(m_drawing->kind)) m_drawing->points[1] = shift ? straight(m_drawing->kind, m_from, at) : at;
        else if (m_drawing->kind == "step") m_drawing->points[0] = at;
        else if (shift) m_drawing->points = {m_from, straight("line", m_from, at)};
        else if (QLineF(m_drawing->points.last(), at).length() * scaled() > 1.5) m_drawing->points << at;
    } else if (m_tool == "crop") {
        if (shift) at = straight("rect", m_from, at);
        m_crop = QRectF(m_from, at).normalized().intersected(QRectF(m_now.base.rect()));
        emit cropChanged();
    } else if (m_selected >= 0) for (QPointF &p : m_now.shapes[m_selected].points) p += at - m_last;
    m_last = at;
    update();
}
void Board::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() == Qt::MiddleButton) { m_dragging = false; setCursor(Qt::ArrowCursor); return; }
    if (!m_held) return;
    m_held = false;
    if (m_drawing) {
        if (m_moved || !two(m_drawing->kind)) { remember(); m_now.shapes << *m_drawing; }
        m_drawing.reset();
        stale();
    } else if (m_tool == "text" && m_handle < 0) {
        const QPointF at = toPicture(e->position());
        m_editing = under(at);
        if (m_editing >= 0 && m_now.shapes[m_editing].kind != "text") m_editing = -1;
        m_textAt = m_editing >= 0 ? m_now.shapes[m_editing].points[0] : at;
        const double h = m_editing >= 0 ? m_now.shapes[m_editing].size : width_();
        const QPointF w = corner() + m_textAt * scaled();
        stale();
        emit askText(w.x(), w.y(), h * 6 * scaled(), m_editing >= 0 ? m_now.shapes[m_editing].text : QString());
    } else if (m_tool == "crop" && m_crop.width() * scaled() < 6) { m_crop = {}; emit cropChanged(); }
    m_handle = -1;
    update();
    emit edited();
}
void Board::mouseDoubleClickEvent(QMouseEvent *e) {          // a text is changed by two clicks on it, whatever the tool
    const int i = ready() ? under(toPicture(e->position())) : -1;
    if (i < 0 || m_now.shapes[i].kind != "text" || !(m_tool.isEmpty() || m_tool == "text")) { mousePressEvent(e); return; }
    m_editing = i;
    m_selected = -1;
    m_textAt = m_now.shapes[i].points[0];
    const QPointF w = corner() + m_textAt * scaled();
    stale();
    emit edited();
    emit askText(w.x(), w.y(), m_now.shapes[i].size * 6 * scaled(), m_now.shapes[i].text);
}
void Board::addText(const QString &text) {
    const int i = m_editing;
    m_editing = -1;
    if (i >= 0) {
        if (m_now.shapes[i].text != text) { remember(); if (text.trimmed().isEmpty()) m_now.shapes.removeAt(i); else m_now.shapes[i].text = text; }
    } else if (!text.trimmed().isEmpty()) { remember(); m_now.shapes << Shape{"text", {m_textAt}, m_color, width_(), text, 0}; }
    stale();
    emit edited();
}

// ---- changes
void Board::setTool(const QString &t) {
    if (m_tool == t) return;
    m_tool = t;
    if (!m_crop.isEmpty()) { m_crop = {}; emit cropChanged(); }
    if (m_selected >= 0) { m_selected = -1; emit edited(); }
    stale();
    emit toolChanged();
}
void Board::setColor(const QColor &c) {
    if (m_color == c) return;
    m_color = c;
    if (m_selected >= 0 && m_now.shapes[m_selected].color != c) { remember(); m_now.shapes[m_selected].color = c; emit edited(); }
    update();
    emit styleChanged();
}
void Board::setStroke(double s) {
    if (m_stroke == s) return;
    m_stroke = s;
    if (m_selected >= 0) { remember(); m_now.shapes[m_selected].size = width_(); emit edited(); }
    update();
    emit styleChanged();
}
void Board::setFrame(bool on) { if (m_frame == on) return; m_frame = on; emit styleChanged(); }
void Board::undo() { if (m_undo.isEmpty()) return; cancel(); m_redo << m_now; m_now = m_undo.takeLast(); m_step = m_now.step; m_selected = -1; stale(); emit pictureChanged(); emit geometry(); emit edited(); }
void Board::redo() { if (m_redo.isEmpty()) return; cancel(); m_undo << m_now; m_now = m_redo.takeLast(); m_step = m_now.step; m_selected = -1; stale(); emit pictureChanged(); emit geometry(); emit edited(); }
void Board::remove() { if (m_selected < 0) return; remember(); m_now.shapes.removeAt(m_selected); m_selected = -1; stale(); emit edited(); }
void Board::twin() {
    if (m_selected < 0) return;
    remember();
    Shape s = m_now.shapes[m_selected];
    const double by = 16 / scaled();
    for (QPointF &p : s.points) p += QPointF(by, by);
    if (s.kind == "step") for (const Shape &o : std::as_const(m_now.shapes)) if (o.kind == "step") s.number = std::max(s.number, o.number + 1);
    m_now.shapes << s;
    m_selected = int(m_now.shapes.size()) - 1;
    stale();
    emit edited();
}
void Board::nudge(int dx, int dy) { if (m_selected < 0) return; remember(); for (QPointF &p : m_now.shapes[m_selected].points) p += QPointF(dx, dy); update(); emit edited(); }
void Board::cancel() {
    m_drawing.reset();
    m_held = false;
    m_editing = -1;
    if (!m_crop.isEmpty()) { m_crop = {}; emit cropChanged(); }
    if (m_selected >= 0) { m_selected = -1; emit edited(); }
    stale();
}
void Board::applyCrop() {
    const QRect r = m_crop.toAlignedRect().intersected(m_now.base.rect());
    m_crop = {};
    emit cropChanged();
    if (r.width() < 2 || r.height() < 2) return;
    remember();
    m_now.base = m_now.base.copy(r);
    for (Shape &s : m_now.shapes) for (QPointF &p : s.points) p -= r.topLeft();
    m_selected = -1;
    m_zoom = 0;
    m_pan = {};
    stale();
    emit pictureChanged(); emit geometry(); emit edited();
    setTool("arrow");
}

// ---- out of here
QImage Board::result() const {
    const QImage i = flat(m_now.base, m_now.shapes);
    return m_frame ? framed(i, QColor("#6d5bd0"), QColor("#d05b9c")) : i;
}
void Board::copy() {
    if (!ready()) return;
    QGuiApplication::clipboard()->setImage(result());
    m_kept = m_step;
    emit edited();
    emit told("Copied", false);
}
void Board::save(const QString &to) {
    if (!ready()) return;
    const QString path = to.isEmpty() ? m_path : to;
    files::pool()->start([this, gone = m_gone, i = result(), path, step = m_step] {
        // apart first: what was there goes to the trash only when the new one is whole
        const QString fresh = QFileInfo(path).path() + "/.barch-shot-" + QString::number(QCoreApplication::applicationPid()) + '.' + QFileInfo(path).suffix();
        QString error;
        bool ok = picture::save(i, fresh, &error);
        if (ok && QFileInfo::exists(path)) if (error = kit::toTrash({path}); !error.isEmpty()) ok = false;
        if (ok) ok = QFile::rename(fresh, path);
        if (!ok) QFile::remove(fresh);
        QMetaObject::invokeMethod(qApp, [this, gone, ok, error, path, step] {
            if (*gone) return;
            if (!ok) { emit told("It was not saved. " + error, true); return; }
            m_kept = step;
            emit edited();
            emit told("Saved as “" + QFileInfo(path).fileName() + "”", false);
            emit saved(path);
        }, Qt::QueuedConnection);
    });
}
void Board::saveTemp(const QJSValue &done) {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(dir);
    const QString path = dir + '/' + QFileInfo(m_path).completeBaseName() + ".png";
    QString error;
    if (!picture::save(result(), path, &error)) { emit told(error, true); return; }
    done.call({path});
}
void Board::readText() {
    if (!ready()) return;
    emit told("Reading…", false);
    files::pool()->start([this, gone = m_gone, i = m_now.base] {
        const QString t = kit::textIn(i);
        QMetaObject::invokeMethod(qApp, [this, gone, t] {
            if (*gone) return;
            if (!t.isEmpty()) QGuiApplication::clipboard()->setText(t);
            emit told(t.isEmpty() ? "No text was found in it" : "Text copied: " + t.simplified().left(70), t.isEmpty());
        }, Qt::QueuedConnection);
    });
}
void Board::readCode() {
    if (!ready()) return;
    files::pool()->start([this, gone = m_gone, i = m_now.base] {
        const QString t = kit::codeIn(i);
        QMetaObject::invokeMethod(qApp, [this, gone, t] {
            if (*gone) return;
            if (!t.isEmpty()) QGuiApplication::clipboard()->setText(t);
            emit told(t.isEmpty() ? "No code was found in it" : "Copied from the code: " + t.simplified().left(70), t.isEmpty());
        }, Qt::QueuedConnection);
    });
}

}  // namespace shot
