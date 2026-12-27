// The capture on the screen and what is being drawn on it. The picture is painted once to the window's size; a stroke repaints
// only itself over it. Everything that is kept is in the picture's own pixels.
#pragma once
#include "shapes.h"

#include <QQuickPaintedItem>
#include <qqmlregistration.h>

#include <memory>

namespace shot {

class Board : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY pictureChanged)
    Q_PROPERTY(bool failed READ failed NOTIFY pictureChanged)
    Q_PROPERTY(QSize pictureSize READ pictureSize NOTIFY pictureChanged)
    Q_PROPERTY(QString tool MEMBER m_tool WRITE setTool NOTIFY toolChanged)          // "" selects
    Q_PROPERTY(QColor color MEMBER m_color WRITE setColor NOTIFY styleChanged)
    Q_PROPERTY(double stroke MEMBER m_stroke WRITE setStroke NOTIFY styleChanged)          // 1 to 12, whatever the picture's size
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY edited)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY edited)
    Q_PROPERTY(bool dirty READ dirty NOTIFY edited)
    Q_PROPERTY(bool any READ any NOTIFY edited)          // a shape is selected
    Q_PROPERTY(bool frame MEMBER m_frame WRITE setFrame NOTIFY styleChanged)
    Q_PROPERTY(double scale_ READ scaled NOTIFY geometry)          // the window's pixels to one of the picture's
    Q_PROPERTY(double zoom READ zoom NOTIFY geometry)          // the screen's pixels to one of the picture's: 1 is its own size
    Q_PROPERTY(bool fits READ fits NOTIFY geometry)
    Q_PROPERTY(QRectF crop READ crop NOTIFY cropChanged)          // being chosen, in the window; empty for none

public:
    explicit Board(QQuickItem *parent = nullptr);
    void paint(QPainter *p) override;
    QString path() const { return m_path; }
    void setPath(const QString &path);
    bool ready() const { return !m_now.base.isNull(); }
    bool failed() const { return m_failed; }
    QSize pictureSize() const { return m_now.base.size(); }
    void setTool(const QString &t);
    void setColor(const QColor &c);
    void setStroke(double s);
    void setFrame(bool on);
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    bool dirty() const { return m_step != m_kept; }
    bool any() const { return m_selected >= 0; }
    double scaled() const;
    double zoom() const { return scaled() * dpr(); }
    bool fits() const { return m_zoom <= 0; }
    QRectF crop() const;
    QImage result() const;          // as it goes out

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void remove();          // the selected one
    Q_INVOKABLE void nudge(int dx, int dy);
    Q_INVOKABLE void twin();          // another like the selected one, beside it
    Q_INVOKABLE void nearer(double by);          // around the pointer, or the middle
    Q_INVOKABLE void setZoom(double z);          // 0: all of it in the window
    Q_INVOKABLE void addText(const QString &text);          // where askText said, or in place of the one being changed
    Q_INVOKABLE void cancel();          // what is under way
    Q_INVOKABLE void applyCrop();
    Q_INVOKABLE void copy();
    Q_INVOKABLE void save(const QString &to);          // empty: over itself, what it was goes to the trash
    Q_INVOKABLE void saveTemp(const QJSValue &done);          // a file for another program: done(path)
    Q_INVOKABLE void readText();
    Q_INVOKABLE void readCode();

signals:
    void pathChanged();
    void pictureChanged();
    void toolChanged();
    void styleChanged();
    void edited();
    void geometry();
    void cropChanged();
    void askText(double x, double y, double height, const QString &text);
    void picked(const QColor &color);          // the dropper's
    void told(const QString &text, bool bad);
    void saved(const QString &path);

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void hoverLeaveEvent(QHoverEvent *) override { m_over = {-1, -1}; if (m_tool == "pick") update(); }
    void hoverMoveEvent(QHoverEvent *e) override;
    void geometryChange(const QRectF &now, const QRectF &before) override;

private:
    struct State { QImage base; QList<Shape> shapes; int step = 0; };
    double dpr() const;
    void hold();          // the picture inside the window
    void nearerAt(QPointF at, double to);
    void loupe(QPainter *p) const;
    QPointF corner() const;          // of the picture in the window
    QPointF toPicture(QPointF p) const { return (p - corner()) / scaled(); }
    double width_() const { return m_stroke * unit(m_now.base.size()); }
    int under(QPointF at) const;
    int handleAt(QPointF at) const;
    QList<QPointF> handles() const;
    void remember();          // before a change
    void stale() { m_cache = {}; update(); }

    QString m_path, m_tool = "arrow";
    QColor m_color{"#ff3b4e"};
    double m_stroke = 4;
    bool m_failed = false, m_frame = false, m_held = false, m_moved = false, m_dragging = false, m_plain = false;
    double m_zoom = 0;          // 0: whatever shows it whole
    QPointF m_pan, m_over{-1, -1};          // of its middle from the window's; the pointer
    State m_now;
    QList<State> m_undo, m_redo;
    int m_step = 0, m_steps = 0, m_kept = 0, m_selected = -1, m_handle = -1, m_editing = -1;
    std::unique_ptr<Shape> m_drawing;
    QPointF m_from, m_last, m_textAt;
    QRectF m_crop;
    QImage m_cache;
    std::shared_ptr<bool> m_gone = std::make_shared<bool>(false);
};

}  // namespace shot
