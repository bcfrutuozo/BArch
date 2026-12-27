// Any picture into a QImage in sRGB, turned the way it was taken: what Qt reads, and on Linux HEIC and AVIF (libheif), JPEG XL
// (libjxl) and the cameras' raw files (libraw, their own preview when it is big enough). Slow: never in the window's thread.
#pragma once
#include <QImage>
#include <QString>
#include <QStringList>

namespace picture {
QImage load(const QString &path, QString *error = nullptr, int most = 0);          // most: the longest side wanted, 0 for all of it
bool shown(const QString &name);          // a name this opens
bool save(const QImage &image, const QString &path, QString *error);          // by its ending; written apart, then given its name
}
