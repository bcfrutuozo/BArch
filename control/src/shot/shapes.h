// What is drawn on a capture: pure, the same painter for the screen and for the file (tests/test_shot.cpp).
#pragma once
#include <QColor>
#include <QImage>
#include <QList>
#include <QPainter>
#include <QPointF>
#include <QString>

namespace shot {

struct Shape {
    QString kind;          // arrow line rect box ellipse pen marker text step hide lens light ruler
    QList<QPointF> points;          // in the picture's pixels: two of them, all of them for pen and marker, one for text and step; a lens: what it looks at, and where it is
    QColor color;
    double size = 4;          // of the stroke, in the picture's pixels
    QString text;
    int number = 0;
};
bool two(const QString &kind);          // drawn between two points
QRectF bounds(const Shape &s);          // with the stroke
bool hit(const Shape &s, QPointF at, double slack);
void paint(QPainter &p, const QImage &base, const Shape &s, const QList<Shape> &all = {});          // all: a lens must not show what another one hides
void paintAll(QPainter &p, const QImage &base, const QList<Shape> &shapes, int except = -1);
QImage flat(const QImage &base, const QList<Shape> &shapes);          // everything in one picture
QPointF straight(const QString &kind, QPointF from, QPointF to);          // with Shift: a square, or a line at 45 degrees
QImage framed(const QImage &image, QColor from, QColor to);          // round corners, a shadow and a colored edge, to show it to others
double unit(QSize picture);          // how much bigger the strokes are on a big picture

// slurp's boxes: every window one can see, "x,y wxh title". What hyprctl -j clients and monitors say.
QString boxes(const QByteArray &clients, const QByteArray &monitors);

}  // namespace shot
