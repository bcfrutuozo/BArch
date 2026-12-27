// How fast a disk is, with a file of ours in a folder of it: nothing that is there is touched. Blocks, for some twenty seconds.
#pragma once
#include <QString>

#include <atomic>
#include <functional>

namespace disks {
struct Speed { QString error; double read = 0, write = 0, read1 = 0, write1 = 0, readMany = 0, writeMany = 0; };          // bytes a second in a row; then 4 KB pieces a second, one at a time and 32
Speed measure(const QString &folder, const std::function<void(const QString &stage, double part, const Speed &soFar)> &told, const std::atomic<bool> &stop, double seconds = 3, double most = 1 << 30);
QString unfit(const QString &fs);          // why this file system is not measured, or nothing
}
