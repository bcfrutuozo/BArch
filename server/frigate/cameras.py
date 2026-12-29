#!/usr/bin/env python3
"""The cameras' links (~/.config/barch/frigate-cameras.txt, "name = link" a line) as Frigate wants them.

cameras.py env <file>      the links, one variable a camera: a secret, whoever has a link sees the camera
cameras.py config <file>   the part of config.yml that names the cameras, with no link in it
"""
import re
import sys


def parse(text):
    """[(name, link)] with Protect's links turned into go2rtc's; lines with no link yet are left out."""
    out, seen = [], set()
    for n, line in enumerate(text.splitlines(), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        name, eq, link = (p.strip() for p in line.partition("="))
        if not eq or not re.fullmatch(r"[a-z][a-z0-9_]*", name):
            raise ValueError(f"line {n}: write it as name = link, the name in small letters, digits and _")
        if name in seen:
            raise ValueError(f"line {n}: {name} is there twice")
        seen.add(name)
        if not link:
            continue
        m = re.fullmatch(r"rtsps?x?://([\w.-]+):(\d+)/([\w-]+)(\?enableSrtp)?", link)
        if not m:
            raise ValueError(f"line {n}: the link of {name} is not one of Protect's (rtsps://address:7441/...)")
        host, port, key = m.group(1, 2, 3)
        out.append((name, f"rtsp://{host}:{port}/{key}" if link.startswith("rtsp://") else f"rtspx://{host}:{port}/{key}"))
    return out


def env(cameras):
    return "".join(f"FRIGATE_CAM_{name.upper()}={link}\n" for name, link in cameras)


def config(cameras):
    s = "\ngo2rtc:\n  streams:\n"
    s += "".join(f"    {name}:\n      - \"{{FRIGATE_CAM_{name.upper()}}}\"\n" for name, _ in cameras)
    s += "\ncameras:\n"
    for name, _ in cameras:
        s += (f"  {name}:\n    ffmpeg:\n      inputs:\n        - path: rtsp://127.0.0.1:8554/{name}\n"
              "          input_args: preset-rtsp-restream\n          roles: [record, detect]\n")
    return s


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] not in ("env", "config"):
        sys.exit(__doc__)
    try:
        with open(sys.argv[2], encoding="utf-8") as f:
            found = parse(f.read())
    except ValueError as e:
        sys.exit(f"cameras: {e}")
    if not found:
        sys.exit("cameras: no link yet")
    sys.stdout.write(env(found) if sys.argv[1] == "env" else config(found))
