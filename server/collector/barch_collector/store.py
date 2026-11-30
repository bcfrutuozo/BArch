"""The collector's SQLite file: every metric over time, events, and which system each PC was running.

A series is (source, metric): "nas", "fw", or the name of a PC, whichever system it runs, so Windows
and Linux make one history; `spans` says which of them it was. A sample is an average with its
minimum, maximum and how many readings it holds, so a minute's peak is not lost. Raw samples older
than `raw_days` are folded into hours, hours are kept `hourly_days`, events `events_days`: nothing
here grows forever. Only this process opens the file (never over SMB).
"""
from __future__ import annotations

import json
import math
import re
import sqlite3
import threading
import time

VERSION = 1
RESERVED = ("nas", "fw")                      # sampled here: no PC may be called this
SYSTEMS = ("windows", "linux")
HOST = re.compile(r"[a-z0-9][a-z0-9-]{0,31}")
METRIC = re.compile(r"[a-z0-9][a-z0-9._-]{0,63}")
MAX_SERIES = 400                              # per PC: a bug there must not fill the NAS
MAX_SAMPLES = 2000                            # per request (a day of minutes and then some)
SPAN_GAP = 600                                # silent for longer: the PC was off or asleep
FUTURE = 300                                  # clocks are not that far apart

SCHEMA = """
CREATE TABLE IF NOT EXISTS series (id INTEGER PRIMARY KEY, source TEXT NOT NULL, metric TEXT NOT NULL, UNIQUE (source, metric));
CREATE TABLE IF NOT EXISTS raw (sid INTEGER NOT NULL, ts INTEGER NOT NULL, avg REAL NOT NULL, min REAL NOT NULL, max REAL NOT NULL,
                                n INTEGER NOT NULL, PRIMARY KEY (sid, ts)) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS hourly (sid INTEGER NOT NULL, ts INTEGER NOT NULL, avg REAL NOT NULL, min REAL NOT NULL, max REAL NOT NULL,
                                   n INTEGER NOT NULL, PRIMARY KEY (sid, ts)) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS events (id INTEGER PRIMARY KEY, ts INTEGER NOT NULL, source TEXT NOT NULL, event TEXT NOT NULL, data TEXT NOT NULL);
CREATE INDEX IF NOT EXISTS events_ts ON events (ts);
CREATE TABLE IF NOT EXISTS spans (id INTEGER PRIMARY KEY, host TEXT NOT NULL, system TEXT NOT NULL, start INTEGER NOT NULL, end INTEGER NOT NULL);
CREATE INDEX IF NOT EXISTS spans_host ON spans (host, end);
CREATE TABLE IF NOT EXISTS state (key TEXT PRIMARY KEY, value TEXT NOT NULL);
"""


def parse_range(s: str) -> int:
    """'24h', '7d', '12w', '1y' -> seconds; ValueError on anything else."""
    m = re.fullmatch(r"(\d{1,4})([hdwy])", s or "")
    if not m or int(m.group(1)) == 0:
        raise ValueError(f"range: {s!r}")
    return int(m.group(1)) * {"h": 3600, "d": 86400, "w": 7 * 86400, "y": 366 * 86400}[m.group(2)]


def _number(v) -> float:
    if isinstance(v, bool) or not isinstance(v, (int, float)):
        raise ValueError(f"not a number: {v!r}")
    try:
        f = float(v)
    except OverflowError:
        raise ValueError("not a finite number") from None
    if not math.isfinite(f):
        raise ValueError("not a finite number")
    return f


def _value(v) -> tuple[float, float, float, int]:
    """A number, or {avg, min, max, n}, as (avg, min, max, n)."""
    if not isinstance(v, dict):
        f = _number(v)
        return f, f, f, 1
    avg = _number(v.get("avg"))
    lo, hi = _number(v.get("min", avg)), _number(v.get("max", avg))
    n = v.get("n", 1)
    if isinstance(n, bool) or not isinstance(n, int) or not 1 <= n <= 100000 or not lo <= avg <= hi:
        raise ValueError("min <= avg <= max and n >= 1")
    return avg, lo, hi, n


def check_push(body, now: float, oldest: float) -> tuple[str, str, list[tuple[int, dict]], int]:
    """What a PC sent, checked: (host, system, [(ts, {metric: (avg, min, max, n)})], samples left out
    because of their time). ValueError when it is malformed, with nothing written."""
    if not isinstance(body, dict):
        raise ValueError("an object is expected")
    host, system = body.get("host"), body.get("system")
    if not isinstance(host, str) or not HOST.fullmatch(host) or host in RESERVED:
        raise ValueError("host")
    if system not in SYSTEMS:
        raise ValueError("system: " + " or ".join(SYSTEMS))
    samples = body.get("samples")
    if not isinstance(samples, list) or len(samples) > MAX_SAMPLES:
        raise ValueError(f"samples: a list of at most {MAX_SAMPLES}")
    rows, skipped = [], 0
    for s in samples:
        if not isinstance(s, dict) or isinstance(s.get("ts"), bool) or not isinstance(s.get("ts"), int) or not isinstance(s.get("metrics"), dict):
            raise ValueError("a sample is {ts, metrics}")
        values = {}
        for m, v in s["metrics"].items():
            if not METRIC.fullmatch(m):
                raise ValueError(f"metric: {m[:80]!r}")
            values[m] = _value(v)
        if oldest <= s["ts"] <= now + FUTURE:
            rows.append((s["ts"], values))
        else:
            skipped += 1
    return host, system, rows, skipped


class Store:
    def __init__(self, path: str):
        self.lock = threading.Lock()
        self.db = sqlite3.connect(path, check_same_thread=False, timeout=10)
        self.db.execute("PRAGMA journal_mode=WAL")
        self.db.execute("PRAGMA synchronous=NORMAL")
        found = self.db.execute("PRAGMA user_version").fetchone()[0]
        if found > VERSION:
            raise RuntimeError(f"the database is version {found}, this code knows {VERSION}")
        self.db.executescript(SCHEMA)
        self.db.execute(f"PRAGMA user_version={VERSION}")
        self.db.commit()
        self.ids = {(s, m): i for i, s, m in self.db.execute("SELECT id, source, metric FROM series")}

    def close(self) -> None:
        with self.lock:
            self.db.close()

    # -- writing
    def _sid(self, source: str, metric: str, limit: int | None = None) -> int:
        sid = self.ids.get((source, metric))
        if sid is None:
            if limit is not None and sum(1 for s, _ in self.ids if s == source) >= limit:
                raise ValueError(f"{source} already has {limit} metrics")
            sid = self.db.execute("INSERT INTO series (source, metric) VALUES (?, ?)", (source, metric)).lastrowid
            self.ids[(source, metric)] = sid
        return sid

    def _undo(self) -> None:
        self.db.rollback()
        self.ids = {(s, m): i for i, s, m in self.db.execute("SELECT id, source, metric FROM series")}

    def record(self, source: str, ts: int, metrics: list[tuple[str, float]], events: list[tuple[str, dict]] = (),
               state: dict[str, dict] | None = None) -> None:
        """One sample taken here, with its events and the state they came from: all of it or nothing, so
        an event is neither lost nor said twice."""
        with self.lock:
            try:
                for m, v in metrics:
                    f = _number(v)
                    self.db.execute("INSERT OR REPLACE INTO raw VALUES (?, ?, ?, ?, ?, 1)", (self._sid(source, m), ts, f, f, f))
                for name, data in events:
                    self.db.execute("INSERT INTO events (ts, source, event, data) VALUES (?, ?, ?, ?)",
                                    (ts, source, name, json.dumps(data, ensure_ascii=False)))
                for k, v in (state or {}).items():
                    self.db.execute("INSERT OR REPLACE INTO state VALUES (?, ?)", (k, json.dumps(v, ensure_ascii=False)))
                self.db.commit()
            except BaseException:
                self._undo()
                raise

    def push(self, host: str, system: str, rows: list[tuple[int, dict]]) -> int:
        """A PC's samples (check_push made them). One sent again changes nothing: the PC may retry."""
        new = 0
        with self.lock:
            try:
                for ts, values in sorted(rows, key=lambda r: r[0]):
                    for m, v in values.items():
                        new += self.db.execute("INSERT OR IGNORE INTO raw VALUES (?, ?, ?, ?, ?, ?)",
                                               (self._sid(host, m, MAX_SERIES), ts, *v)).rowcount
                    self._span(host, system, ts)
                self.db.commit()
            except BaseException:
                self._undo()
                raise
        return new

    def _span(self, host: str, system: str, ts: int) -> None:
        row = self.db.execute("SELECT id, start, end FROM spans WHERE host = ? AND system = ? AND start <= ? AND end >= ? "
                              "ORDER BY end DESC LIMIT 1", (host, system, ts + SPAN_GAP, ts - SPAN_GAP)).fetchone()
        # the other system in between means it was restarted, however quickly
        if row and not self.db.execute("SELECT 1 FROM spans WHERE host = ? AND system != ? AND start > ? AND start <= ?",
                                       (host, system, row[2], ts)).fetchone():
            self.db.execute("UPDATE spans SET start = ?, end = ? WHERE id = ?", (min(row[1], ts), max(row[2], ts), row[0]))
        else:
            self.db.execute("INSERT INTO spans (host, system, start, end) VALUES (?, ?, ?, ?)", (host, system, ts, ts))

    def state(self, key: str) -> dict:
        with self.lock:
            row = self.db.execute("SELECT value FROM state WHERE key = ?", (key,)).fetchone()
        return json.loads(row[0]) if row else {}

    def prune(self, now: float, raw_days: int, hourly_days: int, events_days: int) -> int:
        """Folds whole hours only: one cut in the middle would be written over by its other half."""
        cut = int(now - raw_days * 86400) // 3600 * 3600
        with self.lock:
            try:
                self.db.execute("""INSERT INTO hourly SELECT sid, ts / 3600 * 3600, sum(avg * n) / sum(n), min(min), max(max), sum(n)
                                   FROM raw WHERE ts < ? GROUP BY sid, ts / 3600
                                   ON CONFLICT (sid, ts) DO UPDATE SET avg = (avg * n + excluded.avg * excluded.n) / (n + excluded.n),
                                     min = min(min, excluded.min), max = max(max, excluded.max), n = n + excluded.n""", (cut,))
                folded = self.db.execute("DELETE FROM raw WHERE ts < ?", (cut,)).rowcount
                self.db.execute("DELETE FROM hourly WHERE ts < ?", (int(now - hourly_days * 86400),))
                self.db.execute("DELETE FROM events WHERE ts < ?", (int(now - events_days * 86400),))
                self.db.execute("DELETE FROM spans WHERE end < ?", (int(now - hourly_days * 86400),))
                self.db.execute("DELETE FROM series WHERE id NOT IN (SELECT sid FROM raw) AND id NOT IN (SELECT sid FROM hourly)")
                self.db.commit()
            except BaseException:
                self._undo()
                raise
            self.ids = {(s, m): i for i, s, m in self.db.execute("SELECT id, source, metric FROM series")}
            self.db.execute("PRAGMA wal_checkpoint(TRUNCATE)")
        return folded

    # -- reading
    def metrics(self, source: str = "") -> list[dict]:
        """Every series and its last value (from the hours when there is nothing newer)."""
        out = []
        with self.lock:
            rows = self.db.execute("SELECT id, source, metric FROM series WHERE ? IN ('', source) ORDER BY source, metric", (source,)).fetchall()
            for sid, src, m in rows:
                last = self.db.execute("SELECT ts, avg FROM raw WHERE sid = ? ORDER BY ts DESC LIMIT 1", (sid,)).fetchone() \
                    or self.db.execute("SELECT ts, avg FROM hourly WHERE sid = ? ORDER BY ts DESC LIMIT 1", (sid,)).fetchone()
                if last:
                    out.append({"source": src, "metric": m, "ts": last[0], "value": round(last[1], 3)})
        return out

    def series(self, source: str, metric: str, now: float, span: int, points: int = 240) -> dict:
        points = max(10, min(2000, points))
        since = int(now - span)
        bucket = max(60, span // points)
        with self.lock:
            rows = self.db.execute("""
                SELECT ts / :b * :b, sum(avg * n) / sum(n), min(min), max(max) FROM (
                    SELECT ts, avg, min, max, n FROM raw WHERE sid = :sid AND ts >= :since
                    UNION ALL SELECT ts, avg, min, max, n FROM hourly WHERE sid = :sid AND ts >= :since)
                GROUP BY ts / :b ORDER BY 1""", {"b": bucket, "sid": self.ids.get((source, metric), -1), "since": since}).fetchall()
        pts = [{"t": t, "v": round(a, 3), "min": round(lo, 3), "max": round(hi, 3)} for t, a, lo, hi in rows]
        return {"source": source, "metric": metric, "from": since, "to": int(now), "bucket": bucket, "points": pts}

    def events(self, now: float, span: int, source: str = "", q: str = "", limit: int = 200) -> list[dict]:
        with self.lock:
            rows = self.db.execute("""SELECT ts, source, event, data FROM events
                WHERE ts >= ? AND ? IN ('', source) AND (? = '' OR instr(lower(event || ' ' || data), lower(?)))
                ORDER BY ts DESC, id DESC LIMIT ?""", (int(now - span), source, q, q, max(1, min(2000, limit)))).fetchall()
        return [{"ts": ts, "source": s, "event": e, "data": json.loads(d)} for ts, s, e, d in rows]

    def spans(self, now: float, span: int, host: str = "") -> list[dict]:
        with self.lock:
            rows = self.db.execute("SELECT host, system, start, end FROM spans WHERE end >= ? AND ? IN ('', host) ORDER BY start",
                                   (int(now - span), host)).fetchall()
        return [{"host": h, "system": s, "start": a, "end": b} for h, s, a, b in rows]

    def status(self) -> dict:
        with self.lock:
            count = lambda t: self.db.execute(f"SELECT count(*) FROM {t}").fetchone()[0]  # noqa: E731
            return {"series": len(self.ids), "raw": count("raw"), "hourly": count("hourly"), "events": count("events"),
                    "start": self.db.execute("SELECT min(t) FROM (SELECT min(ts) t FROM raw UNION ALL SELECT min(ts) FROM hourly)").fetchone()[0],
                    "now": int(time.time())}
