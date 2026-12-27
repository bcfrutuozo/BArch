#!/usr/bin/env python3
"""The earlier versions of one file, for BArch Files (control/qml/files): the snapshots of the disk, git, the backup on the NAS.

    versions.py local -- FILE           [{kind: snapshot|git, id, time, size, what}], newest first
    versions.py backup -- FILE          the same out of the restic repository, which takes a second
    versions.py get KIND ID -- FILE     writes that version into ~/.cache/barch/files/versions, read only, and prints its path

Reads only: the file itself is never touched. Linux and Windows (there with no snapshots).
"""

import datetime
import hashlib
import json
import os
import re
import subprocess
import sys

HOME = os.path.expanduser("~")
WINDOWS = os.name == "nt"
CACHE = os.path.join(HOME, ".cache", "barch", "files", "versions")
MOST = 12


def run(cmd, env=None, cwd=None, stdout=subprocess.PIPE, timeout=60):
    """The command's result, or None when it cannot run."""
    try:
        return subprocess.run(cmd, env=env, cwd=cwd, stdin=subprocess.DEVNULL, stdout=stdout, stderr=subprocess.PIPE, timeout=timeout,
                              creationflags=0x08000000 if WINDOWS else 0)
    except (OSError, subprocess.TimeoutExpired):
        return None


# ---------------------------------------------------------------- pure (agent/tests/test_versions.py)

def distinct(found, now):
    """One of each content: [(id, mtime, size)] newest snapshot first, without the ones like the file is `now` (mtime, size).
    The same version seen by many snapshots is told once, by the oldest that has it, which lives as long as any."""
    kept = {}
    for sid, mtime, size in found:
        if (int(mtime), size) != (int(now[0]), now[1]):
            kept[(int(mtime), size)] = sid
    return [(sid, m, size) for (m, size), sid in sorted(kept.items(), key=lambda kv: -kv[0][0])]


def git_log(text):
    """git log --format=%H%x1f%ct%x1f%s as [(commit, time, subject)]."""
    out = []
    for line in text.splitlines():
        parts = line.split("\x1f")
        if len(parts) == 3 and parts[1].isdigit():
            out.append((parts[0], int(parts[1]), parts[2]))
    return out


def when(text):
    """restic's 2026-12-26T21:33:07.123456789-03:00 as seconds."""
    m = re.match(r"(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d)(?:\.\d+)?(Z|[+-]\d\d:\d\d)$", text or "")
    if not m:
        return 0
    return int(datetime.datetime.fromisoformat(m[1] + ("+00:00" if m[2] == "Z" else m[2])).timestamp())


def restic_found(data, path):
    """restic find --json as [(snapshot, mtime, size)] of exactly `path`."""
    return [(snap.get("snapshot", ""), when(m.get("mtime")), m.get("size", 0))
            for snap in data or [] for m in snap.get("matches") or [] if m.get("path") == path and m.get("type", "file") == "file"]


def inside(path):
    """A path's name inside restic: C:\\Users is /C/Users there."""
    m = re.match(r"([A-Za-z]):[\\/](.*)", path)
    return "/" + m[1].upper() + "/" + m[2].replace("\\", "/") if m else path


def literal(path):
    """restic find and restore take patterns: this one is only itself."""
    return re.sub(r"([\\*?\[\]])", r"\\\1", path)


# ---------------------------------------------------------------- snapshots (snapper: <subvolume>/.snapshots/<n>/snapshot)

def subvolume(path):
    """The closest folder above with snapshots this user may read."""
    d = os.path.dirname(path)
    while True:
        s = os.path.join(d, ".snapshots")
        if os.path.isdir(s) and os.access(s, os.R_OK | os.X_OK):
            return d
        if os.path.dirname(d) == d or os.path.ismount(d):          # another disk is not in this one's snapshots
            return None
        d = os.path.dirname(d)


def snapshots(path, now):
    if WINDOWS or not (top := subvolume(path)):
        return []
    rel, base, found = os.path.relpath(path, top), os.path.join(top, ".snapshots"), []
    for n in sorted((n for n in os.listdir(base) if n.isdigit()), key=int, reverse=True):
        try:
            st = os.stat(os.path.join(base, n, "snapshot", rel), follow_symlinks=False)
        except OSError:
            continue
        found.append((n, st.st_mtime, st.st_size))
    return [{"kind": "snapshot", "id": i, "time": int(m), "size": s, "what": "Snapshot"} for i, m, s in distinct(found, now)]


# ---------------------------------------------------------------- git

def git(path, *args, **kw):
    # looking at a file must not run what its repository configures
    return run(["git", "-c", "core.fsmonitor=false", *args], cwd=os.path.dirname(path), **kw)


def commits(path):
    name = "./" + os.path.basename(path)
    r = git(path, "log", f"-{MOST}", "--format=%H%x1f%ct%x1f%s", "--", name)
    if not r or r.returncode:
        return []
    now = git(path, "hash-object", "--", name)
    now = now.stdout if now else b""
    out = []
    for commit, t, subject in git_log(r.stdout.decode("utf-8", "replace")):
        blob = git(path, "rev-parse", "--verify", "-q", f"{commit}:{name}")
        if blob and blob.returncode == 0 and blob.stdout != now:          # deleted there, or what the file is now
            out.append({"kind": "git", "id": commit, "time": t, "what": subject})
    return out


# ---------------------------------------------------------------- the backup

def restic_setup():
    """(environment, host) of this system's snapshots in the repository, or None without the password."""
    conf = os.path.join(HOME, ".config", "barch")
    password = os.path.join(conf, "backup", "password")
    if not os.path.exists(password):
        return None
    repo = "//NASfrutuozo/organization/desktops/bcfrutuozo/restic" if WINDOWS else "/mnt/NASfrutuozo/organization/desktops/bcfrutuozo/restic"
    try:
        with open(os.path.join(conf, "backup-windows.conf" if WINDOWS else "backup.conf"), encoding="utf-8") as f:
            for line in f:
                m = re.match(r"\s*BACKUP_REPO=[\"']?([^\"'#\s]+)", line)
                repo = m[1] if m else repo
    except OSError:
        pass
    if not WINDOWS and repo.startswith("/") and not os.path.exists(os.path.join(repo, "config")):
        return None          # the NAS is not mounted
    env = dict(os.environ, RESTIC_REPOSITORY=repo, RESTIC_PASSWORD_FILE=password)
    if not WINDOWS:
        env["RESTIC_CACHE_DIR"] = os.path.join(HOME, ".cache", "restic")
    import platform
    return env, platform.node() + ("-windows" if WINDOWS else "")


def backups(path, now):
    setup = restic_setup()
    if not setup:
        return []
    env, host = setup
    r = run(["restic", "find", "--json", "--no-lock", "--host", host, literal(inside(path))], env=env)
    try:
        data = json.loads(r.stdout) if r and r.returncode == 0 else []
    except ValueError:
        data = []
    # restic answers in no order of time; which snapshot of equal ones does not matter
    return [{"kind": "backup", "id": i, "time": m, "size": s, "what": "Backup on the NAS"} for i, m, s in distinct(restic_found(data, inside(path)), now)][:MOST]


# ---------------------------------------------------------------- one version, as a file

def get(kind, vid, path):
    if not re.fullmatch(r"[0-9a-f]{1,64}", vid):
        raise ValueError("not a version")
    stem, ext = os.path.splitext(os.path.basename(path))
    key = hashlib.sha256(f"{kind}|{vid}|{path}".encode()).hexdigest()[:16]
    folder = os.path.join(CACHE, key)
    dest = os.path.join(folder, f"{stem} ({kind} {vid[:8]}){ext}")
    if os.path.exists(dest):
        return dest
    os.makedirs(CACHE, mode=0o700, exist_ok=True)
    os.makedirs(folder, mode=0o700, exist_ok=True)
    part = dest + ".part"
    with open(part, "wb") as out:
        if kind == "snapshot":
            top = subvolume(path)
            if not top:
                raise ValueError("the snapshots cannot be read")
            with open(os.path.join(top, ".snapshots", vid, "snapshot", os.path.relpath(path, top)), "rb") as f:
                while chunk := f.read(1 << 20):
                    out.write(chunk)
            ok = True
        elif kind == "git":
            r = git(path, "cat-file", "blob", f"{vid}:./{os.path.basename(path)}", stdout=out)
            ok = r is not None and r.returncode == 0
        elif kind == "backup" and (setup := restic_setup()):
            r = run(["restic", "dump", "--no-lock", vid, inside(path)], env=setup[0], stdout=out, timeout=580)
            ok = r is not None and r.returncode == 0
        else:
            ok = False
    if not ok:
        os.unlink(part)
        raise ValueError("this version could not be read")
    os.chmod(part, 0o400)
    os.replace(part, dest)
    return dest


def main(argv):
    if "--" not in argv or argv.index("--") != len(argv) - 2:
        print(__doc__, file=sys.stderr)
        return 2
    args, path = argv[:-2], os.path.abspath(argv[-1])
    if args[:1] == ["get"] and len(args) == 3:
        try:
            print(get(args[1], args[2], path))
        except (OSError, ValueError) as e:
            print(e, file=sys.stderr)
            return 1
        return 0
    try:
        st = os.stat(path)
        now = (st.st_mtime, st.st_size)
    except OSError:
        now = (0, -1)
    found = {"local": lambda: snapshots(path, now) + commits(path), "backup": lambda: backups(path, now)}.get(args[0] if args else "")
    if not found:
        print(__doc__, file=sys.stderr)
        return 2
    print(json.dumps(sorted(found(), key=lambda v: -v["time"])))
    return 0


if __name__ == "__main__":
    if WINDOWS:
        sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main(sys.argv[1:]))
