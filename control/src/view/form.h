// Writing on a PDF, always into a new file: its own fields, and text, pictures and highlights put over a page. poppler's GLib side
// does it, kept apart from the rest here. Blocks: never in the window's thread.
#pragma once
#include <QColor>
#include <QImage>
#include <QList>
#include <QRectF>
#include <QString>
#include <QVariant>

namespace view {

// everything in points, from the page's top left
struct Field {
    int page = 0, id = 0;
    QString kind, name;          // text, check, radio, choice, sign
    QRectF at;
    QVariant value;          // a text, or true and false
    QStringList options;
    bool many = false, fixed = false;          // many: lines of text; fixed: read only
    double size = 0;          // of its letters; 0: as they fit
};
struct Mark {
    QString kind;          // text, picture, highlight
    int page = 0;
    QRectF at;
    QString text;
    double size = 12;
    QColor color;
    QImage image;
};
QList<Field> fieldsOf(const QString &path, const QString &password);
QString writeOn(const QString &path, const QString &password, const QString &to, const QHash<int, QVariant> &values, const QList<Mark> &marks);          // values by the field's id; the error, or nothing
QImage inkOnly(const QImage &photo);          // a signature on paper: the paper goes, the ink stays, cut to it
QImage penned(const QList<QList<QPointF>> &strokes, double width);          // one drawn with the mouse

}  // namespace view
