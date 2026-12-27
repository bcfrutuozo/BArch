#!/usr/bin/env python3
"""Everything about one file or folder, for BArch Files' Properties (control/qml/files/Properties.qml). Reads only, Linux and Windows.

    fileinfo.py show -- PATH       {title, sections: [{title, rows: [[name, value]]}], permissions}, quick
    fileinfo.py size -- FOLDER     {files, folders, bytes, disk, partial}: everything inside, on the same disk, up to 45 s
    fileinfo.py hash -- FILE       {sha256}
"""

import datetime
import hashlib
import json
import os
import re
import stat
import subprocess
import sys
import time

WINDOWS = os.name == "nt"
SIZE_S = 45
ATTRS = {"a": "append only", "A": "no access times", "c": "compress", "C": "no copy-on-write", "d": "no dump", "i": "immutable",
         "m": "do not compress", "S": "synchronous", "V": "verity"}          # lsattr's, as btrfs has them
NTFS = {0x1: "read-only", 0x2: "hidden", 0x4: "system", 0x800: "compressed", 0x4000: "encrypted", 0x200: "sparse"}


# ---------------------------------------------------------------- pure (agent/tests/test_fileinfo.py)

def size(n):
    text = f"{n:,} bytes"
    v, u = float(n), 0
    while v >= 999.5 and u < 5:
        v, u = v / 1000, u + 1
    return text if not u else f"{v:.1f} {['', 'KB', 'MB', 'GB', 'TB', 'PB'][u]}  ({text})"


def permissions(mode):
    """The mode as a table for the window: who may do what, and the special bits in words."""
    who = [{"who": w, "read": bool(mode & r), "write": bool(mode & wr), "run": bool(mode & x)} for w, r, wr, x in (
        ("Owner", stat.S_IRUSR, stat.S_IWUSR, stat.S_IXUSR), ("Group", stat.S_IRGRP, stat.S_IWGRP, stat.S_IXGRP), ("Others", stat.S_IROTH, stat.S_IWOTH, stat.S_IXOTH))]
    special = [text for bit, text in ((stat.S_ISUID, "setuid: runs as its owner"), (stat.S_ISGID, "setgid: " + ("new files take its group" if stat.S_ISDIR(mode) else "runs as its group")),
                                      (stat.S_ISVTX, "sticky: only a file's owner deletes it")) if mode & bit]
    return {"text": stat.filemode(mode), "octal": f"{stat.S_IMODE(mode):04o}", "who": who, "special": special, "folder": stat.S_ISDIR(mode)}


def extents(text):
    """filefrag -v: {count, blocks, compressed, shared} (in blocks), or None."""
    rows = re.findall(r"^\s*\d+:\s*\d+\.\.\s*\d+:\s*\d+\.\.\s*\d+:\s*(\d+):(.*)$", text, re.M)
    if not rows:
        return None
    out = {"count": len(rows), "blocks": 0, "compressed": 0, "shared": 0}
    for length, rest in rows:
        flags = rest.split(":")[-1].strip().split(",")
        out["blocks"] += int(length)
        out["compressed"] += int(length) if "encoded" in flags else 0
        out["shared"] += int(length) if "shared" in flags else 0
    return out


def share(part, whole):
    return "none" if not part else "all of it" if part >= whole else f"{max(1, min(99, round(100 * part / whole)))} %"


def mount_of(mountinfo, target):
    """(mount point, type, source, options, subvolume) of the mount at `target`, the one on top when there are many."""
    for line in reversed(mountinfo.splitlines()):
        left, _, right = line.partition(" - ")
        a, b = left.split(), right.split()
        if len(a) > 5 and len(b) > 2 and re.sub(r"\\([0-7]{3})", lambda m: chr(int(m[1], 8)), a[4]) == target:
            options = a[5].split(",") + b[2].split(",")
            return target, b[0], b[1], options, next((o[7:] for o in options if o.startswith("subvol=")), "")
    return None


# ---------------------------------------------------------------- asking the system

def run(*cmd):
    try:
        r = subprocess.run(cmd, stdin=subprocess.DEVNULL, capture_output=True, timeout=8, env=dict(os.environ, LC_ALL="C.UTF-8"))
        return r.stdout.decode("utf-8", "replace").strip() if r.returncode == 0 else ""
    except (OSError, subprocess.TimeoutExpired):
        return ""


def moment(t):
    when = datetime.datetime.fromtimestamp(t)
    days = (datetime.date.today() - when.date()).days
    ago = "today" if days == 0 else "yesterday" if days == 1 else f"{days} days ago" if 0 < days < 60 else f"{days // 30} months ago" if 0 < days < 730 else f"{days // 365} years ago" if days > 0 else "in the future"
    return f"{when.day} {when:%b %Y, %H:%M:%S}  ({ago})"


def person(uid, group=False):
    try:
        import grp
        import pwd
        return f"{grp.getgrgid(uid).gr_name if group else pwd.getpwuid(uid).pw_name}  ({uid})"
    except (KeyError, ImportError):
        return str(uid)


def born(path, st):
    t = getattr(st, "st_birthtime", 0)
    if not t and not WINDOWS:
        text = run("stat", "-c", "%.W", "--", path).replace(",", ".")
        t = float(text) if re.fullmatch(r"\d+(\.\d+)?", text) else 0
    return moment(t) if t else "not kept by this disk"


def storage(path, st):
    """How the disk holds it: the mount, and what btrfs or NTFS tell; and whether it keeps when a file was last read."""
    with open("/proc/self/mountinfo", encoding="utf-8", errors="replace") as f:
        info = f.read()
    target = path if os.path.isdir(path) and not os.path.islink(path) else os.path.dirname(path)
    target = os.path.realpath(target)
    while not os.path.ismount(target):
        target = os.path.dirname(target)
    if not (m := mount_of(info, target)):
        return [], True
    where, kind, source, options, sub = m
    network = kind in ("cifs", "smb3", "nfs", "nfs4")
    rows = [["Disk", f"{source}  on  {where}"], ["File system", kind + ("  (read-only)" if "ro" in options else "")]]
    regular, folder = stat.S_ISREG(st.st_mode), stat.S_ISDIR(st.st_mode)
    if kind == "btrfs":
        rows.append(["Subvolume", (sub or "?") + (f"  (id {n})" if (n := run("btrfs", "inspect-internal", "rootid", path)) else "") + ("  this folder is its top" if st.st_ino == 256 and folder else "")])
        own = run("btrfs", "property", "get", path, "compression").partition("=")[2]
        wide = next((o.partition("=")[2] for o in options if o.startswith(("compress=", "compress-force="))), "")
        rows.append(["Compression", own + "  (set on it)" if own else wide + "  (the whole disk's)" if wide else "off"])
    if regular and not network and st.st_size and (e := extents(run("filefrag", "-v", path))):
        rows.append(["Pieces", f"{e['count']:,}" + ("  (whole, not fragmented)" if e["count"] == 1 else "")])
        if kind == "btrfs":
            rows.append(["Compressed", share(e["compressed"], e["blocks"])])
            rows.append(["Shared", share(e["shared"], e["blocks"]) + ("  (with snapshots or copies: takes no room twice)" if e["shared"] else "")])
    if kind in ("ntfs3", "ntfs"):
        try:
            bits = int.from_bytes(os.getxattr(path, "system.ntfs_attrib"), "little")
            rows.append(["NTFS", ", ".join(t for b, t in NTFS.items() if bits & b) or "no special attribute"])
        except OSError:
            pass
    elif not network:
        if flags := run("lsattr", "-d", "--", path).split(" ")[0]:          # nothing when it may not be read
            rows.append(["Attributes", ", ".join(ATTRS.get(c, c) for c in flags if c != "-") or "none"])
    return rows, "noatime" not in options


def extras(path):
    """What few files have, told only when there: ACLs, capabilities, extended attributes, the package it came in."""
    rows = []
    for line in run("getfacl", "-cp", "--", path).splitlines():
        kind, _, rest = line.partition(":")
        who, _, rights = rest.partition(":")
        if kind in ("user", "group") and who:
            rows.append(["ACL " + kind, f"{who}: {rights.split()[0]}"])
    if caps := run("getcap", "--", path).rpartition(" ")[2]:
        rows.append(["Capabilities", caps])
    try:
        for name in os.listxattr(path, follow_symlinks=False)[:12]:
            if name.startswith("system."):          # the ACLs, told above
                continue
            v = os.getxattr(path, name, follow_symlinks=False)
            text = v.rstrip(b"\0").decode("utf-8", "replace")
            rows.append([name, text[:200] if text.isprintable() else f"{len(v)} bytes"])
    except OSError:
        pass
    if path.startswith(("/usr/", "/etc/", "/opt/", "/boot/", "/var/")) and not os.path.isdir(path):
        owner = re.search(r" is owned by (\S+) (\S+)", run("pacman", "-Qo", "--", path))
        rows.append(["Package", f"{owner[1]}  {owner[2]}" if owner else "none: not installed by a package"])
    return rows


def show(path):
    st = os.lstat(path)
    link = stat.S_ISLNK(st.st_mode)
    folder = stat.S_ISDIR(st.st_mode)
    kind = "" if WINDOWS or folder else run("file", "-b", "--", path)
    mime = "" if WINDOWS or folder or link else run("file", "-b", "--mime", "--", path)
    kinds = {stat.S_IFDIR: "Folder", stat.S_IFLNK: "Link", stat.S_IFIFO: "Pipe", stat.S_IFSOCK: "Socket", stat.S_IFBLK: "Block device", stat.S_IFCHR: "Character device"}
    general = [["Kind", kinds.get(stat.S_IFMT(st.st_mode), kind or "File")], ["Address", path]]
    if mime:
        general.append(["Content", mime])
    if link:
        general.append(["Points to", os.readlink(path) + ("" if os.path.exists(path) else "  (nothing there: broken)")])
    if not folder:
        general.append(["Size", size(st.st_size)])
        if not WINDOWS and stat.S_ISREG(st.st_mode):
            disk = st.st_blocks * 512
            saved = f"  {round(100 * (1 - disk / st.st_size))} % less than its size" if disk and disk < st.st_size * 0.99 else ""
            general.append(["On the disk", size(disk) + saved])
    times = [["Created", born(path, st)], ["Modified", moment(st.st_mtime)], ["Last read", moment(st.st_atime)]]
    if not WINDOWS:          # there st_ctime is the creation
        times.insert(2, ["Changed", moment(st.st_ctime) + "  its name, owner or permissions too"])
    out = {"title": os.path.basename(path) or path, "folder": folder, "file": stat.S_ISREG(st.st_mode), "sections": [{"title": "General", "rows": general}, {"title": "Dates", "rows": times}]}
    if WINDOWS:
        bits = st.st_file_attributes
        out["sections"].append({"title": "NTFS", "rows": [["Attributes", ", ".join(t for b, t in NTFS.items() if bits & b) or "none"], ["You may", "change it" if os.access(path, os.W_OK) else "only read it"]]})
        return out
    disk, reads = storage(path, st)
    if not reads:
        times[-1][1] += "  not kept up to date: noatime"
    may = [t for t, a in (("read", os.R_OK), ("write", os.W_OK), ("enter" if folder else "run", os.X_OK)) if os.access(path, a)]
    out["permissions"] = dict(permissions(st.st_mode), owner=person(st.st_uid), group=person(st.st_gid, True), you=", ".join(may) or "nothing")
    out["sections"].append({"title": "On the disk", "rows": disk + [["Inode", f"{st.st_ino}" + (f"  ({st.st_nlink} names for the same file)" if st.st_nlink > 1 and not folder else "")]]})
    if rows := extras(path):
        out["sections"].append({"title": "More", "rows": rows})
    return out


def total(path):
    """Everything inside, each file of many names once, other disks mounted in it left out."""
    out = {"files": 0, "folders": 0, "bytes": 0, "disk": 0, "partial": False, "unread": 0}
    top, seen, dirs, end = os.lstat(path).st_dev, set(), [path], time.monotonic() + SIZE_S
    while dirs:
        try:
            with os.scandir(dirs.pop()) as it:
                for e in it:
                    if time.monotonic() > end:
                        return dict(out, partial=True)
                    try:
                        st = e.stat(follow_symlinks=False)
                    except OSError:
                        continue
                    if e.is_dir(follow_symlinks=False):
                        out["folders"] += 1
                        if WINDOWS or st.st_dev == top:
                            dirs.append(e.path)
                        continue
                    out["files"] += 1
                    if st.st_nlink > 1:
                        if (st.st_dev, st.st_ino) in seen:
                            continue
                        seen.add((st.st_dev, st.st_ino))
                    out["bytes"] += st.st_size
                    out["disk"] += getattr(st, "st_blocks", 0) * 512
        except OSError:
            out["unread"] += 1
    return out


def told(t):
    """total() as the window's row."""
    text = f"{'More than ' if t['partial'] else ''}{size(t['bytes'])}, {t['files']:,} {'file' if t['files'] == 1 else 'files'} in {t['folders']:,} {'folder' if t['folders'] == 1 else 'folders'}"
    if t["disk"] and t["disk"] < t["bytes"] * 0.95:
        text += f", {size(t['disk']).partition('  (')[0]} on the disk"
    return text + (f". {t['unread']:,} folders you may not read were left out" if t["unread"] else "")


def main(argv):
    if len(argv) != 3 or argv[1] != "--" or argv[0] not in ("show", "size", "hash"):
        print(__doc__, file=sys.stderr)
        return 2
    path = os.path.abspath(argv[2])
    try:
        if argv[0] == "show":
            out = show(path)
        elif argv[0] == "size":
            out = {"text": told(total(path))}
        else:
            if not stat.S_ISREG(os.stat(path).st_mode):
                raise OSError("not a file")
            with open(path, "rb") as f:
                out = {"sha256": hashlib.file_digest(f, "sha256").hexdigest()}
    except OSError as e:
        out = {"error": e.strerror or str(e)}
    print(json.dumps(out))
    return 0


if __name__ == "__main__":
    if WINDOWS:
        sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main(sys.argv[1:]))
