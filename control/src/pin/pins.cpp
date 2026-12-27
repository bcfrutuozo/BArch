#include "pins.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QPainter>
#include <QQuickWindow>

namespace pin {

void Picture::setPath(const QString &path) {
    if (path == m_path) return;
    m_path = path;
    m_image = path.isEmpty() ? QImage() : QImage(path);
    m_scaled = {};
    emit pathChanged();
    update();
}
void Picture::paint(QPainter *p) {
    if (m_image.isNull()) return;
    const double dpr = window() ? window()->effectiveDevicePixelRatio() : 1;
    const QSize to = (size() * dpr).toSize();
    if (to.isEmpty()) return;
    if (m_scaled.size() != to) m_scaled = to == m_image.size() ? m_image : m_image.scaled(to, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    p->drawImage(QRectF({0, 0}, size()), m_scaled);
}
void Picture::copy() const { QGuiApplication::clipboard()->setImage(m_image); }

}  // namespace pin
