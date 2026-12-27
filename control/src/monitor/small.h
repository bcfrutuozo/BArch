// Small files of /proc and /sys, without QFile's weight
#pragma once
#include <QByteArray>
#include <QString>

#include <fcntl.h>
#include <unistd.h>

namespace monitor {

inline QByteArray slurp(const char *path) {
    const int f = ::open(path, O_RDONLY | O_CLOEXEC);
    if (f < 0) return {};
    QByteArray out;
    char b[8192];
    for (ssize_t n; (n = ::read(f, b, sizeof b)) > 0;) out.append(b, n);
    ::close(f);
    return out;
}
inline QString line(const QString &path) { return QString::fromUtf8(slurp(path.toLocal8Bit().constData())).trimmed(); }

}  // namespace monitor
