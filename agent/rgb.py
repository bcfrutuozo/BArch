#!/usr/bin/env python3
"""barch rgb: the machine's lights from the terminal (keyboard, mouse, board, fans, graphics card, memory).

It only edits ~/.local/state/barch/rgb.json, as BArch Control's Lighting page does (control/src/machine/lightsettings.h);
barch-lightsd (control/src/lightsd) follows the file and paints. Nothing here opens a device.

    rgb.py status [--json]       settings, and whether the service runs
    rgb.py control on|off        the lights, the board's screen and the mouse's buttons are ours / go back to their own
    rgb.py on|off                lights on / off
    rgb.py color <tone|#hex>     which color: a tone of the palette (accent, green, red...) or a hex
    rgb.py brightness <0-100>
    rgb.py effect static|rainbow
    rgb.py apply                 paint again (restarts the service)
    rgb.py flash [tone|#hex] [times]   the keyboard and the mouse blink, then back (the rules of agent/rules.json use it)

The theme comes from ~/.local/state/quickshell/theme.json (written by the bar, previews included).
`resolve()` and `changed()` are pure and covered by agent/tests/test_rgb.py.
"""
from __future__ import annotations

import json
import re
import subprocess
import sys
import time
from pathlib import Path

HOME = Path.home()
STATE_HOME = HOME / ".local/state"          # as the C++ side: it does not read XDG_STATE_HOME
THEME = STATE_HOME / "quickshell/theme.json"
SETTINGS = STATE_HOME / "barch/rgb.json"
FLASH = STATE_HOME / "barch/rgb-flash.json"
UNIT = "barch-lightsd.service"
DEFAULTS = {"enabled": True, "color": "accent", "brightness": 100, "effect": "static", "control": False}
HEX = re.compile(r"^#?([0-9a-fA-F]{6})$")


def read(p: Path) -> dict:
    try:
        o = json.loads(p.read_text())
    except (OSError, ValueError):
        return {}
    return o if isinstance(o, dict) else {}


def write(p: Path, o: dict):
    p.parent.mkdir(parents=True, exist_ok=True)
    tmp = p.with_suffix(".tmp")
    tmp.write_text(json.dumps(o, indent=2) + "\n")
    tmp.replace(p)


def palette() -> dict:
    return read(THEME).get("colors", {})


def resolve(color: str, pal: dict) -> str | None:
    """A palette tone or a hex → '#rrggbb'."""
    m = HEX.match(pal.get(color, "") or color)
    return "#" + m.group(1).lower() if m else None


def changed(cmd: str, args: list[str], pal: dict) -> dict | None:
    """What a command changes in rgb.json (the keys it does not know are left alone); None: not understood."""
    if cmd in ("on", "off") and not args:
        return {"enabled": cmd == "on"}
    if len(args) != 1:
        return None
    a = args[0]
    if cmd == "control" and a in ("on", "off"):
        return {"control": a == "on"}
    if cmd == "effect" and a in ("static", "rainbow"):
        return {"effect": a}
    if cmd == "brightness" and a.isdigit():
        return {"brightness": min(100, int(a))}
    if cmd == "color" and (c := resolve(a, pal)):
        return {"color": a if a in pal else c, "base": c, "enabled": True}
    return None


def running() -> bool:
    return subprocess.run(["systemctl", "--user", "-q", "is-active", UNIT]).returncode == 0


def restart() -> bool:
    return subprocess.run(["systemctl", "--user", "restart", UNIT]).returncode == 0


def status() -> dict:
    return {"ok": True, **DEFAULTS, **read(SETTINGS), "running": running()}


def main(argv: list[str]) -> int:
    as_json = "--json" in argv
    argv = [a for a in argv if a != "--json"]
    cmd, args = (argv[0] if argv else "status"), argv[1:]
    if cmd == "status" and not args:
        s = status()
        print(json.dumps(s) if as_json else
              f"{'on' if s['enabled'] else 'off'} · {s['color']} · {s['effect']} · brightness {s['brightness']}% · "
              + ("the lights are ours, service " + ("running" if s["running"] else "NOT running") if s["control"]
                 else "not controlled (barch rgb control on)"))
        return 0
    if cmd == "apply" and not args:
        out = {"ok": bool(read(SETTINGS).get("control")) and restart()}
        if not out["ok"]:
            out["error"] = "the lights are not controlled, or the service did not start"
    elif cmd == "flash" and len(args) <= 2 and (len(args) < 2 or args[1].isdigit()):
        color = resolve(args[0] if args else "red", palette())
        if not color:
            print(f"rgb: unknown color '{args[0] if args else 'red'}' (a palette tone or #rrggbb)", file=sys.stderr)
            return 2
        out = {"ok": running(), "flash": color, "times": int(args[1]) if len(args) > 1 else 3}
        if out["ok"]:
            write(FLASH, {"color": color, "times": out["times"], "at": time.time()})
        else:
            out["error"] = f"{UNIT} is not running"
    else:
        new = changed(cmd, args, palette())
        if new is None:
            print(__doc__.split("\n\n")[2], file=sys.stderr)
            return 2
        write(SETTINGS, {**read(SETTINGS), **new})
        out = {"ok": True, **new}
        if new.get("control") and not running() and not restart():
            out = {"ok": False, "error": f"{UNIT} did not start"}
    print(json.dumps(out) if as_json else "ok" if out["ok"] else f"rgb: {out['error']}")
    return 0 if out["ok"] else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
