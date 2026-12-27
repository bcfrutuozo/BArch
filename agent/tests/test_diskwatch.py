"""agent/diskwatch.py: the kernel's disk errors and the mounts that are missing.

    python3 -m unittest discover -s agent/tests
"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import diskwatch as dw  # noqa: E402

FSTAB = """# a comment
UUID=aaaa /            btrfs rw,noatime,subvol=/@ 0 0
UUID=BBBB /games       ntfs3 uid=1000,windows_names,noatime,nofail 0 0
UUID=CCCC /media/old   ext4  ro,noatime 0 0
//nas/x   /mnt/x       cifs  _netdev,nofail,x-systemd.automount 0 0
/dev/mapper/vault /mnt/Vault f2fs noatime,nofail,x-systemd.device-timeout=10s 0 0
/dev/mapper/win /mnt/Windows ntfs3 ro,nofail,noauto,x-systemd.automount 0 0
/dev/zram0 none swap defaults 0 0
"""
PROC = """/dev/mapper/cryptroot / btrfs rw,noatime,ssd 0 0
/dev/nvme0n1p1 /games ntfs3 rw,noatime 0 0
/dev/sdc1 /media/old ext4 ro,noatime 0 0
"""


class Kernel(unittest.TestCase):
    def test_disk_errors(self):
        for line, want in {
            # this machine, 2026-12-22 to 24
            "nvme 0000:02:00.0: AMD-Vi: Event logged [IO_PAGE_FAULT domain=0x0010 address=0xff1e4000 flags=0x0000]": ("iommu", "0000:02:00.0"),
            # as the kernel's sources write them
            "nvme nvme0: controller is down; will reset: CSTS=0xffffffff, PCI_STATUS=0xffff": ("controller", "nvme0"),
            "nvme nvme1: I/O tag 12 (100c) opcode 0x2 (I/O Cmd) QID 5 timeout, aborting req_op:READ(0) size:131072": ("controller", "nvme1"),
            "nvme nvme0: Disabling device after reset failure: -19": ("controller", "nvme0"),
            "nvme0n1: I/O Cmd(0x2) @ LBA 2048, 8 blocks, I/O Error (sct 0x2 / sc 0x81) MORE DNR": ("io", "nvme0n1"),
            "critical medium error, dev nvme0n1, sector 2048 op 0x0:(READ) flags 0x0 phys_seg 1 prio class 2": ("io", "nvme0n1"),
            "I/O error, dev sda, sector 0 op 0x1:(WRITE) flags 0x800 phys_seg 1 prio class 2": ("io", "sda"),
            "Buffer I/O error on dev dm-0, logical block 0, async page read": ("io", "dm-0"),
            "BTRFS error (device dm-0): bdev /dev/mapper/cryptroot errs: wr 0, rd 1, flush 0, corrupt 0, gen 0": ("btrfs", "dm-0"),
            "BTRFS warning (device dm-0): csum failed root 5 ino 257 off 0 csum 0x1 expected csum 0x2 mirror 1": ("btrfs", "dm-0"),
            "BTRFS critical (device dm-0 state EA): corrupt leaf: root=2 block=1 slot=1": ("btrfs", "dm-0"),
            "BTRFS info (device dm-0 state E): forced readonly": ("readonly", "dm-0"),
            "ntfs3(nvme0n1p1): Mark volume as dirty due to NTFS errors": ("ntfs", "nvme0n1p1"),
        }.items():
            self.assertEqual(dw.classify(line), want, line)

    def test_what_is_not_an_error(self):
        for line in (
            # this machine, 2026-12-26
            'ntfs3(nvme0n1p1): ino=4c86, "vkd3d-proton.cache" mmap(write) compressed not supported',
            'ntfs3(nvme0n1p1): volume is dirty and "force" flag is not set!',          # mount.missing says it
            "ntfs3: 28 callbacks suppressed",
            "nvme nvme0: 32/0/0 default/read/poll queues",
            "BTRFS info (device dm-0): scrub: finished on devid 1 with status: 0",
            "BTRFS warning (device dm-0): excessive commit stats",
            "critical target error, dev sda, sector 2048 op 0x3:(DISCARD) flags 0x0 phys_seg 1 prio class 2",
            "nvidia 0000:01:00.0: AMD-Vi: Event logged [IO_PAGE_FAULT domain=0x000f address=0x0 flags=0x0000]",
        ):
            self.assertIsNone(dw.classify(line), line)

    def test_message(self):
        d = dw.message("io", "SN770 (nvme0)", 3, "x" * 999)
        self.assertEqual((d["text"], len(d["line"])), ("SN770 (nvme0): a read or a write failed (3 times)", 300))
        self.assertEqual((dw.whole("nvme0n1p1"), dw.whole("sda1"), dw.whole("dm-0")), ("nvme0", "sda", "dm-0"))


class Mounts(unittest.TestCase):
    def test_expected(self):
        self.assertEqual([w["mount"] for w in dw.expected(FSTAB)], ["/", "/games", "/media/old"])

    def test_states(self):
        want = dw.expected(FSTAB)
        self.assertEqual(dw.mounts(want, PROC), {})
        self.assertEqual(dw.mounts(want, PROC.replace("/ btrfs rw", "/ btrfs ro").replace("/games", "/other")),
                         {"/": "readonly", "/games": "missing"})

    def test_said_once_at_the_second_look_and_when_back(self):
        st, bad = {}, {"/games": "missing"}
        self.assertEqual([dw.changes(bad, st) for _ in range(4)], [[], [("mount.missing", "/games")], [], []])
        self.assertEqual(dw.changes({}, st), [("mount.back", "/games")])
        self.assertEqual((dw.changes({}, st), st), ([], {}))

    def test_a_blink_is_not_said(self):
        st = {}
        self.assertEqual(dw.changes({"/games": "missing"}, st) + dw.changes({}, st), [])


if __name__ == "__main__":
    unittest.main()
