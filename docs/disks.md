# BArch Disks

What is in each disk, its health and speed, and what is written on a stick (`control/src/disks`, `control/qml/disks`; "Disks" in the
launcher, `barch disks [disk or image]`). Linux only.

- Every disk with its partitions, what is free, mount, unmount, eject, check a file system (only looking). Health comes from
  `agent/disk.py`, the same lines as BArch Control.
- **Speed**: in a row and in 4 KB pieces, with a file of its own that is removed after; some twenty seconds, and the last result is kept.
  Not on NTFS: reading there can hang ntfs3 ([machine.md](machine.md)).
- **Write an image**: an ISO or a saved disk, also in `.xz`, `.gz`, `.bz2` or `.zst`. It compares the sum with a `SHA256SUMS` beside it, says when the image will not
  start a computer, writes it, then **reads everything back** and compares.
- **Format**: FAT32, exFAT (package `exfatprogs`), NTFS, ext4, btrfs, F2FS, writing zeros first or not. **Save it to a file**: the whole disk.

## What it never writes over

Only sticks, cards and external disks can be erased. Refused, with the reason in the window: a disk inside the machine, the system's,
any `/etc/fstab` mounts (the Toolkit and the Vault), LUKS, BitLocker, LVM or RAID, one mounted outside `/run/media`, a read-only one, and any **protected** by hand.
The name has to be typed. Right before writing it checks that it is still the same disk (serial, model and size), and opens it so that
the kernel refuses if anything else holds it. udisks does the opening, and its password question is the bar's.

`tests/test_disks.cpp` covers those rules. `tests/disks-vm.sh <build folder>` formats and writes for real inside a virtual machine whose
disks are files in a temporary folder: run it after any change to `disk.cpp`, `raw.cpp` or `store.cpp`, never the same on a real disk.
