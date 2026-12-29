// Windows: the partition of this PC's Linux as the drive L:, read-only, by a program kept outside the repo. `unlock` asks for the
// LUKS passphrase in a window of its own, opens the drive and shows it; `lock` closes it, as locking Windows does.
#pragma once
#include <QDir>
#include <QString>

namespace linuxdrive {
inline constexpr auto kDevice = "linux";          // what Places calls it for Desk::mount and eject
inline QString script() { return QDir::homePath() + "/.local/share/barch/linux-ro/linux_ro.py"; }
}
