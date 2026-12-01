"""BArch itself against GitHub, for agent/events.py: scripts/update.sh check, once per start of the daemon.

parse() and events() are pure (agent/tests/test_repo.py).
"""
from __future__ import annotations

import subprocess
from pathlib import Path

SCRIPT = Path(__file__).resolve().parent.parent / "scripts/update.sh"
FIRST_S = 60             # the bar (the notification's button) and the network come up first
RETRY_S = 60
TRIES = 30

NUMBERS = ("behind", "unpushed", "unmerged", "dirty", "pending")


def parse(out: str) -> dict:
    """The key=value lines of `update.sh check`; {} when they are not all there."""
    d: dict = dict(line.split("=", 1) for line in out.splitlines() if "=" in line)
    try:
        return d | {k: int(d[k]) for k in NUMBERS}
    except (KeyError, ValueError):
        return {}


def events(st: dict) -> list[tuple[str, dict]]:
    """repo.update: GitHub has something newer; repo.local: the other system cannot get what is only here."""
    out = []
    if st["behind"] or st["pending"]:
        text = st["text"] + (f". Only here: {st['local']}" if st["local"] else "")
        out.append(("repo.update", {"behind": st["behind"], "branch": st["branch"], "text": text}))
    elif st["local"]:
        out.append(("repo.local", {"branch": st["branch"], "text": st["local"]}))
    return out


def check() -> dict:
    """{} when GitHub could not be asked."""
    try:
        r = subprocess.run(["bash", str(SCRIPT), "check"], capture_output=True, text=True, timeout=90, stdin=subprocess.DEVNULL)
    except (OSError, subprocess.TimeoutExpired):
        return {}
    return parse(r.stdout) if r.returncode == 0 else {}
