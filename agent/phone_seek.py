#!/usr/bin/env python3
"""Drags the iPhone's song to a place. Apple's media service takes no position, only "skip forward" and "skip back" of a
length each app chooses (Plexamp: 30 s and 10 s), so the place is reached with a few of them, as near as they allow.
Used by the bar's media panel (quickshell/media/MediaWidget.qml).

    phone_seek.py <seconds>
    phone_seek.py can          {"app", "commands", "seek"}: whether its bar can be dragged

Spotify is asked itself, to the exact second, when it is connected (spotify.py): its songs do not skip.

An app's lengths are measured on the first drag in it and kept in ~/.cache/barch/phone-skips.json. A skip that would pass
the end of the song, and start the next one, is never sent.
"""
import json
import subprocess
import sys
import time
from pathlib import Path

import spotify

KEPT = Path.home() / ".cache/barch/phone-skips.json"
BUS = ["io.weirdware.BlueFerry", "/io/weirdware/BlueFerry", "io.weirdware.BlueFerry.Media1", "SendMediaCommand"]
SETTLE = 1.0          # the phone says where it is about this long after a skip
MOST = 45             # skips in one drag


def plan(pos: float, target: float, length: float, forward: float, back: float) -> list[str]:
    """The skips from pos to target: the nearest place, a third of a second given up for each skip spared."""
    best = (abs(target - pos), 0, 0)
    for a in range(MOST + 1):
        for b in range(MOST + 1 - a):
            cost = abs(pos + a * forward - b * back - target) + (a + b) / 3
            if cost < best[0]:
                best = (cost, a, b)
    _, a, b = best
    out: list[str] = []
    while a or b:
        if a and pos + forward < length - 3:
            out.append("skip-forward")
            pos, a = pos + forward, a - 1
        elif b:
            out.append("skip-backward")
            pos, b = max(0.0, pos - back), b - 1
        else:          # only skips past the end are left
            break
    return out


def status() -> dict:
    r = subprocess.run(["blueferry", "media", "status", "--json"], capture_output=True, text=True, timeout=8)
    return json.loads(r.stdout)


def send(command: str) -> None:
    subprocess.run(["busctl", "--user", "--auto-start=no", "call", *BUS, "s", command], capture_output=True, timeout=8, check=True)


SKIPS = {"skip-forward", "skip-backward"}


def can(now: dict, connected: bool) -> bool:
    """now: BlueFerry's status."""
    if not now["track"]["duration"]:
        return False
    return (now["player"]["name"] == "Spotify" and connected) or SKIPS <= set(now["supported_commands"])


def spotify_seek(target: float, title: str) -> bool:
    """False when it is not this song that Spotify says plays (another device's, or it has not caught up)."""
    playing = spotify.now()
    if not playing or playing["title"].casefold() != (title or "").casefold():
        return False
    spotify.seek(min(target, playing["length"] - 2))
    return True


def measure(command: str, track: str) -> float:
    """How far one skip goes, by sending it: apps skip a round 5, 10, 15, 30 s, and what is read is a second off either way."""
    before = status()["track"]["elapsed"] or 0
    began = time.monotonic()
    send(command)
    time.sleep(SETTLE + 0.3)
    now = status()
    if now["track"]["title"] != track:
        return 0
    played = time.monotonic() - began if now["player"]["state"] == "playing" else 0
    return 5.0 * round(abs((now["track"]["elapsed"] or 0) - before - played) / 5)


def seek(target: float) -> int:
    now = status()
    app, track, length = now["player"]["name"], now["track"]["title"], now["track"]["duration"] or 0
    pos = now["track"]["elapsed"] or 0
    if app == "Spotify" and spotify.connected() and spotify_seek(target, track):
        time.sleep(0.7)          # until the phone says so too
        return 0
    if not SKIPS <= set(now["supported_commands"]) or not length:
        print("the phone's app does not skip", file=sys.stderr)
        return 1
    target = max(0.0, min(target, length - 4))
    try:
        kept = json.loads(KEPT.read_text())
    except (OSError, ValueError):
        kept = {}
    if app not in kept:
        # with room on both sides: going back from the start, or on from the end, says nothing
        if pos + 60 > length or pos < 60:
            order = ("skip-forward", "skip-backward") if pos + 60 <= length else ("skip-backward", "skip-forward")
        else:
            order = ("skip-forward", "skip-backward") if target > pos else ("skip-backward", "skip-forward")
        far = {c: measure(c, track) for c in order}
        if min(far.values()) < 2:
            print("the skips of this app could not be measured", file=sys.stderr)
            return 1
        kept[app] = [far["skip-forward"], far["skip-backward"]]
        KEPT.parent.mkdir(parents=True, exist_ok=True)
        KEPT.write_text(json.dumps(kept))
    for _ in range(2):          # and once more, should one have been lost
        now = status()
        if now["track"]["title"] != track:
            return 1
        steps = plan(now["track"]["elapsed"] or 0, target, length, *kept[app])
        if not steps:
            break
        for c in steps:
            send(c)
            time.sleep(0.08)
        time.sleep(SETTLE)
        target = min(target + SETTLE + len(steps) * 0.1, length - 4) if now["player"]["state"] == "playing" else target
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        sys.exit(2)
    try:
        if sys.argv[1] == "can":
            phone = status()
            print(json.dumps({"app": phone["player"]["name"] or "", "commands": phone["supported_commands"], "seek": can(phone, spotify.connected())}))
            sys.exit(0)
        sys.exit(seek(float(sys.argv[1])))
    except (spotify.Refused, OSError, ValueError, KeyError, subprocess.SubprocessError) as e:
        print(f"phone_seek: {e}", file=sys.stderr)
        sys.exit(1)
