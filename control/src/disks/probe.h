// Is the disk whole, and as big as it says? Fake sticks answer yes to every write and keep only the first gigabytes. Knows nothing of
// which disk it is; blocks, for as long as it takes.
#pragma once
#include "raw.h"

#include <sys/types.h>

namespace disks {

struct Io {          // a test puts a false stick here
    std::function<ssize_t(char *, size_t, off_t)> read, write;
    std::function<void()> flush;          // on the disk, and out of the memory
};
Io of(int fd);
struct Surface { QString text; int bad = 0; double at = -1; };          // at: the first one that cannot be read
Surface readAll(const Io &io, double size, const Told &told, const std::atomic<bool> &stop);          // changes nothing
QString tryAll(const Io &io, double size, bool whole, const Told &told, const std::atomic<bool> &stop);          // everything there is lost; not whole: some 400 places all along it

}  // namespace disks
