"""What each World of Warcraft addon costs in boss fights: BArch Export's Perf.lua keeps the game's own profiler numbers of
the last fights, which the game writes at /reload and at logout.

    python3 agent/wow_perf.py [fights]      # the last fights (default 5) and every addon's average over them

parse() and total() are pure (agent/tests/test_wow_perf.py).
"""
from __future__ import annotations

import sys
from datetime import datetime
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import wow_collection  # noqa: E402
import wow_place  # noqa: E402

FILES = "WTF/Account/*/SavedVariables/BArchExport.lua"


def parse(lua: str) -> list[dict]:
    """The fights of BArchPerfDB, oldest first, their addons as {name: (ms, peak, over5, over10, over50)}."""
    out = []
    for f in wow_collection.read_lua(lua).get("BArchPerfDB") or []:
        rows = [line.split("|") for line in f.get("addons", "").split(";")]
        out.append(f | {"addons": {r[0]: (float(r[1]), float(r[2]), int(r[3]), int(r[4]), int(r[5])) for r in rows if len(r) == 6}})
    return out


def total(fights: list[dict]) -> list[tuple]:
    """(addon, average ms per frame weighted by the fights' length, worst peak, frames over 5, 10 and 50 ms), dearest first."""
    seconds = sum(f["seconds"] for f in fights) or 1
    out = []
    for name in {n for f in fights for n in f["addons"]}:
        rows = [(f["seconds"], f["addons"][name]) for f in fights if name in f["addons"]]
        out.append((name, sum(s * r[0] for s, r in rows) / seconds, max(r[1] for _, r in rows), *(sum(r[i] for _, r in rows) for i in (2, 3, 4))))
    return sorted(out, key=lambda r: -r[1])


def main() -> int:
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 5
    fights = [f for p in Path(wow_place.game_dir()).glob(FILES) for f in parse(p.read_text(encoding="utf-8", errors="replace"))]
    fights = sorted(fights, key=lambda f: f["at"])[-n:]
    if not fights:
        print("No fight measured yet: fight a boss, then /reload.")
        return 1
    for f in fights:
        print(f"{datetime.fromtimestamp(f['at']):%Y-%m-%d %H:%M}  {f['boss']}  {f['seconds'] // 60}:{f['seconds'] % 60:02}  "
              f"{'kill' if f.get('kill') else 'wipe'}  addons {sum(a[0] for a in f['addons'].values()):.2f} ms per frame")
    print(f"\n{'addon':28} {'ms/frame':>8} {'peak ms':>8} {'>5 ms':>6} {'>10 ms':>6} {'>50 ms':>6}")
    for name, ms, peak, a, b, c in total(fights)[:20]:
        print(f"{name:28} {ms:8.3f} {peak:8.1f} {a:6} {b:6} {c:6}")
    print("The peak is the session's, loading screens included.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
