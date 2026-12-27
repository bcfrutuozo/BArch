// The picture of a file: a Papirus one where that theme is, always with a glyph of the Symbols font to fall back on (Windows).
#pragma once
#include <QMimeType>
#include <QString>

namespace files {
struct Look { QString icon, glyph, type; };          // icon: relative to Papirus' 64x64, folders with %1 for the color
QMimeType mimeOf(const QString &name);               // by the name only: nothing is read
Look folderLook(const QString &path);
Look fileLook(const QString &name);
QString kindOf(const QString &name);                 // image, video, audio, pdf, archive, text or other
bool editable(const QString &path);                  // a text, by its content when the name does not tell (fstab), or one only root may read
}
