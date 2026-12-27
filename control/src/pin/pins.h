// One picture on the screen: read once and held, for its file may be written over or go away.
#pragma once
#include <QImage>
#include <QQuickPaintedItem>
#include <qqmlregistration.h>

namespace pin {

class Picture : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QSize size_ READ size_ NOTIFY pathChanged)          // in its own pixels; empty when it could not be read

public:
    using QQuickPaintedItem::QQuickPaintedItem;
    void paint(QPainter *p) override;
    QString path() const { return m_path; }
    QSize size_() const { return m_image.size(); }
    void setPath(const QString &path);
    Q_INVOKABLE void copy() const;

signals:
    void pathChanged();

private:
    QString m_path;
    QImage m_image, m_scaled;
};

}  // namespace pin
