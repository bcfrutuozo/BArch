"""What to press and when in a boss fight, worked out ahead from the clock (agent/wow.py, quickshell/wow).

The game writes the start of a fight to its log at once, and the rest when it likes: seconds late, or everything at the
end (4 minutes, measured). So the plan runs on the clock alone; what does arrive (a phase that began, the cooldowns
really used) only corrects what is still to come. The fights are in
wow_plans.json (Heroic); any other boss gets the cooldowns and what hurt the raid in the previous tries. Pure: no
files but that one, no clock.
"""
from __future__ import annotations

import collections
import json
from pathlib import Path

PLANS = Path(__file__).resolve().parent / "wow_plans.json"
END_S = 600                                    # planned up to here
WINGS_S, POTION_S, GUARD_S = 60, 300, 60       # Avenging Wrath, potions, Divine Protection
OPENER_S = 3
HOLD_S = 25                                    # wings wait this long for a burst window
AHEAD_S = 2                                    # the defensive goes up before the hit
LATE_S = 15                                    # how old the log's news may be when it is read
SAME_S = 10                                    # a peak this close to a known hit is that hit


def plans(path: Path = PLANS) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


class Plan:
    """One fight's plan. see() takes what the log tells (seconds from the pull) and says whether the plan changed."""

    def __init__(self, fight: dict | None, peaks: list[dict] = ()):
        self.known = fight is not None
        self.phases = fight["phases"] if fight else [{"name": "", "hits": []}]
        self.source = fight["source"] if fight else "none"
        self.starts: list[tuple[int, float]] = [(0, 0.0)]       # (phase, when), the ones that did begin
        self.used: dict[str, float] = {}                        # the last time each cooldown was really used
        self.now = 0.0                                          # the log is known up to here
        self.peaks = list(peaks)
        self.healer = False                                     # nothing to burst: only what is coming and the defensive

    def following(self, i: int) -> int | None:
        n = self.phases[i].get("next", i + 1)
        return n if n < len(self.phases) else None

    def cast(self, at: float, spell: str) -> bool:
        """An enemy's cast: did the next phase begin with it?"""
        i, began = self.starts[-1]
        for _ in range(2):                                      # a phase of fixed length may have passed in between
            n = self.following(i)
            if n is None:
                return False
            phase = self.phases[n]
            for name, offset in phase.get("anchor", []):
                if name == spell and at - began >= phase.get("after", 0):
                    self.starts.append((n, at - offset))
                    self.now = at
                    return True
            if not self.phases[i].get("exact"):
                return False
            i, began = n, began + self.phases[i]["lasts"]
            if at < began:
                return False
        return False

    def use(self, at: float, what: str) -> bool:
        self.used[what] = self.now = at
        return True

    def spans(self) -> list[tuple[int, float, float, bool]]:
        """(phase, from, to, guessed): the ones seen, then the ones expected."""
        out = []
        for k, (i, at) in enumerate(self.starts):
            if k + 1 < len(self.starts):
                n, then = self.starts[k + 1]
                out.append((i, at, then, False))
                continue
            guessed = False
            while i is not None and at < END_S:
                n, lasts = self.following(i), self.phases[i].get("lasts")
                to = at + lasts if lasts and n is not None else END_S
                out.append((i, at, to, guessed))
                guessed = guessed or not self.phases[i].get("exact")
                i, at = n, to
        return out

    def hits(self) -> list[dict]:
        out = []
        for i, began, to, guessed in self.spans():
            phase = self.phases[i]
            every, turn = phase.get("every"), 0.0
            here = []
            while True:
                for at, kind, what, detail in phase["hits"]:
                    if began + turn + at < to:
                        here.append({"at": began + turn + at, "kind": kind, "what": what, "detail": detail, "guessed": guessed})
                if not every or began + turn + every >= to:
                    break
                turn += every
            for p in self.peaks:
                at = began + p["at"]
                if p["phase"] == i and at < to and all(abs(at - h["at"]) > SAME_S for h in here if h["kind"].startswith("hit")):
                    here.append({"at": at, "kind": "hit1", "what": p["name"], "detail": "it hurt in the last try", "guessed": guessed})
            out += here
        return sorted(out, key=lambda h: h["at"])

    def items(self) -> list[dict]:
        """[{at, kind: def|heal|burst|watch, text, detail, guessed}] in order."""
        hits, out = self.hits(), []
        # wings: whenever they are back, or a little later when a window is near
        windows = [h for h in hits if h["kind"] == "burst"]
        at = self.used["wings"] + WINGS_S if "wings" in self.used else OPENER_S
        if self.now:                                            # ready for a while and not used: now, as soon as it is read
            at = max(at, self.now + LATE_S)
        potion = self.used["potion"] + POTION_S if "potion" in self.used else 0
        while at < END_S and not self.healer:
            w = next((h for h in windows if -5 <= h["at"] - at <= HOLD_S), None)
            if w:
                at = max(at, w["at"])
            drink = at >= potion
            if drink:
                potion = at + POTION_S
            out.append({"at": at, "kind": "burst", "text": "Avenging Wrath" + (" + potion" if drink else ""),
                        "detail": ". ".join(filter(None, [w["what"], w["detail"]])) if w else "", "guessed": bool(w and w["guessed"])})
            at += WINGS_S
        for w in windows:
            if not self.healer and not any(abs(o["at"] - w["at"]) <= HOLD_S for o in out):
                out.append({"at": w["at"], "kind": "watch", "text": w["what"], "detail": w["detail"], "guessed": w["guessed"]})
        # the defensive: the heavy hits choose first
        taken = [self.used["guard"]] if "guard" in self.used else []
        for h in sorted((h for h in hits if h["kind"].startswith("hit")), key=lambda h: (h["kind"] == "hit1", h["at"])):
            at = max(0.0, h["at"] - AHEAD_S)
            if at < self.now:                                   # gone, and what was really pressed is in `used`
                continue
            item = {"at": at, "detail": ": ".join(filter(None, [h["what"], h["detail"]])), "guessed": h["guessed"]}
            if all(abs(at - t) >= GUARD_S for t in taken):
                taken.append(at)
                out.append({**item, "kind": "def", "text": "Divine Protection"})
            elif h["kind"] == "hit2":
                out.append({**item, "kind": "heal", "text": "Word of Glory"})
            else:
                out.append({**item, "at": h["at"], "kind": "watch", "text": h["what"], "detail": h["detail"]})
        out += [{"at": h["at"], "kind": "watch", "text": h["what"], "detail": h["detail"], "guessed": h["guessed"]}
                for h in hits if h["kind"] == "watch"]
        return [{**o, "at": round(o["at"], 1)} for o in sorted(out, key=lambda o: o["at"])]

    def told(self) -> dict:
        return {"known": self.known, "source": self.source, "items": self.items(),
                "phases": [{"name": self.phases[i]["name"], "at": round(a, 1), "guessed": g} for i, a, _, g in self.spans()]}


def peaks(damage: list[tuple[float, str, float]], length: float, starts: list[tuple[int, float]]) -> list[dict]:
    """When the raid took twice the usual: [{phase, at (seconds into it), name}]. damage: (seconds, spell, amount)."""
    step = 4
    total, by = collections.Counter(), collections.defaultdict(collections.Counter)
    for at, spell, amount in damage:
        k = int(at // step)
        total[k] += amount
        by[k][spell] += amount
    usual = sum(total.values()) / max(1.0, length / step)
    out, last = [], -100.0
    for k in sorted(total):
        at = float(k * step)
        if at < 8 or total[k] < 1.9 * usual or at - last < 20:
            continue
        last = at
        i, began = [s for s in starts if s[1] <= at][-1]
        out.append({"phase": i, "at": round(at - began, 1), "name": by[k].most_common(1)[0][0]})
    return out
