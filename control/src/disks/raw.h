// Bytes to and from a whole disk, given an open file of it: written, read back and compared. Knows nothing of which disk it is.
// Blocks: never in the window's thread.
#pragma once
#include <QString>

#include <atomic>
#include <functional>

namespace disks {

using Told = std::function<void(const QString &stage, double done, double all)>;          // stage: writing, checking, reading; all: 0 when not known
struct Written { QString error, sha256; double bytes = 0; };

bool packed(const QString &image);          // .xz .gz .bz2 .zst: undone on the way
double plainSize(const QString &image);          // what it takes on the disk; 0 when it cannot be told before
Written writeImage(const QString &image, int disk, double room, const Told &told, const std::atomic<bool> &stop);
Written saveImage(int disk, double size, const QString &to, const Told &told, const std::atomic<bool> &stop);          // zeros take no room in the file
QString digest(const QString &file, const Told &told, const std::atomic<bool> &stop);          // sha256, or empty
QString promised(const QString &file);          // what a SHA256SUMS or <file>.sha256 beside it says it should be
QString kindOf(const QString &image);          // "", or why it will not start a computer

}  // namespace disks
