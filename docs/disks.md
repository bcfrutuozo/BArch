# BArch Disks

What is in each disk, its health and speed, and what is written on a stick (`control/src/disks`, `control/qml/disks`; "Disks" in the
launcher, `barch disks [disk or image]`). Linux only.

- Every disk with its partitions, what is free, mount, unmount, eject, check a file system (only looking). Health comes from
  `agent/disk.py`, the same lines as BArch Control.
- **Speed**: in a row and in 4 KB pieces, with a file of its own that is removed after; some twenty seconds, and the last result is kept.
  Not on NTFS: reading there can hang ntfs3 ([machine.md](machine.md)).
- **Write an image**: an ISO or a saved disk, also in `.xz`, `.gz`, `.bz2` or `.zst`. It compares the sum with a `SHA256SUMS` beside it, says when the image will not
  start a computer, writes it, then **reads everything back** and compares.
- **Format**: FAT32, exFAT (package `exfatprogs`), NTFS, ext4, btrfs, F2FS, writing zeros first or not, with a password (LUKS) or not.
  **Save it to a file**: the whole disk.

## Partitions

A click on a piece of the map, or on its line, says what can be done with it:

- **Resize**, smaller or larger, with the files in it: ext4, btrfs, NTFS and FAT. exFAT and F2FS cannot be shrunk by anything on Linux. The file system is
  checked before and after.
- **File system…**: another one in the same partition. Emptying it, or **keeping the files**: they are copied to this machine
  (`~/.local/share/barch/disks`), compared, the partition is formatted, they go back and are compared again. If anything goes wrong the copy
  stays, and the window says where. What the new one cannot hold (a file over 4 GB on FAT32, names, links) is said before starting.
- New partition in the free space, delete, rename, repair, unlock and lock a LUKS one, a new table (GPT or MBR).
- **Read all of it** looks for bad places, only reading. **Is it a false one?** fills a stick and reads it back, to catch one that says it is
  larger than it is: that erases it.
- **Open an image as a disk**: an ISO (read only) or a saved disk (what is changed in it stays in the file).

## What it never writes over

Only sticks, cards and external disks can be erased. Refused, with the reason in the window: a disk inside the machine, the system's,
any `/etc/fstab` mounts (the Toolkit and the Vault), LUKS, BitLocker, LVM or RAID, one mounted outside `/run/media`, a read-only one, and any **protected** by hand.
A LUKS disk of one's own can be let go by typing its name, until the window closes. The name has to be typed. Right before writing it checks that it is still the same disk (serial, model and size), and opens it so that
the kernel refuses if anything else holds it. udisks does the opening, and its password question is the bar's.

`tests/test_disks.cpp` covers those rules. `tests/disks-vm.sh <build folder>` formats and writes for real inside a virtual machine whose
disks are files in a temporary folder: run it after any change to `disk.cpp`, `raw.cpp`, `change.cpp`, `probe.cpp`, `udisks.cpp` or `store.cpp` (two machines at once, a couple of minutes), never the same on a real disk.
