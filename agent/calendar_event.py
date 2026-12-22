#!/usr/bin/env python3
"""One event of the mail server's calendar, read, edited, created or deleted from the bar
(barch calendar event|edit|new|delete).

The sync (vdirsyncer) stays read only: an edit goes straight to the server, for that event alone, and only if nobody
changed it since the last sync (If-Match). The server's text is kept line by line, only what changed is rewritten: a
calendar library would drop or reorder what Axigen and the iPhone keep in it. describe(), apply() and create() are pure.
"""
import argparse
import base64
import configparser
import datetime as dt
import json
import os
import re
import sqlite3
import sys
import urllib.error
import urllib.parse
import urllib.request
import uuid
from zoneinfo import ZoneInfo

DIR = os.path.expanduser("~/.config/barch/calendar")
STATUS = os.path.expanduser("~/.local/share/vdirsyncer/status-mail/mail.items")
PLACE_EXTRAS = ("X-APPLE-STRUCTURED-LOCATION", "GEO")   # the old place's map


class Refused(Exception):
    """Something to tell the user, as is."""


# ---- the text ----

def unfold(text):
    return re.sub(r"\r?\n[ \t]", "", text).replace("\r\n", "\n").rstrip("\n").split("\n")


def fold(line):
    out, size = [], 0
    for ch in line:
        n = len(ch.encode())
        if size + n > 73:
            out.append("\r\n ")
            size = 1
        out.append(ch)
        size += n
    return "".join(out)


def split(line):
    """name, parameters (with their ;), value"""
    m = re.match(r'([A-Za-z0-9-]+)((?:;(?:"[^"]*"|[^":])*)?):(.*)$', line, re.S)
    return (m[1].upper(), m[2], m[3]) if m else ("", "", line)


def escape(v):
    return v.replace("\\", "\\\\").replace(";", "\\;").replace(",", "\\,").replace("\n", "\\n")


def unescape(v):
    return re.sub(r"\\(.)", lambda m: "\n" if m[1] in "nN" else m[1], v)


def event_lines(lines):
    """Indexes of the event's own lines: not its alarms', nor those of a changed occurrence."""
    found, stack, own = [], [], []
    for i, line in enumerate(lines):
        name, _, value = split(line)
        if name == "BEGIN":
            stack.append(value.upper())
            if stack[-1] == "VEVENT":
                own = []
        elif name == "END":
            if stack and stack.pop() == "VEVENT":
                found.append((own, i))
        elif stack and stack[-1] == "VEVENT":
            own.append(i)
    for own, end in found:
        if not any(split(lines[i])[0] == "RECURRENCE-ID" for i in own):
            return own, end
    raise Refused("No event in the server's answer")


# ---- dates: what is shown is this machine's time, what is written keeps the event's zone ----

def zone_of(params):
    m = re.search(r';TZID="?([^";:]+)"?', params)
    if not m:
        return None
    try:
        return ZoneInfo(m[1])
    except (KeyError, ValueError, OSError):
        raise Refused(f"Unknown time zone: {m[1]}") from None


def parse(params, value):
    if re.fullmatch(r"\d{8}", value):
        return dt.datetime.strptime(value, "%Y%m%d").date()
    t = dt.datetime.strptime(value.rstrip("Z"), "%Y%m%dT%H%M%S")
    zone = dt.timezone.utc if value.endswith("Z") else zone_of(params)
    return t.replace(tzinfo=zone).astimezone().replace(tzinfo=None) if zone else t


def written(params, value, when):
    if not isinstance(when, dt.datetime):
        return when.strftime("%Y%m%d")
    if value.endswith("Z"):
        return when.astimezone(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    zone = zone_of(params)
    return (when.astimezone(zone) if zone else when).strftime("%Y%m%dT%H%M%S")


def duration(value):
    m = re.fullmatch(r"\+?P(?:(\d+)W)?(?:(\d+)D)?(?:T(?:(\d+)H)?(?:(\d+)M)?(?:(\d+)S)?)?", value)
    if not m:
        raise Refused("This event's length cannot be read here")
    w, d, h, mi, s = (int(x or 0) for x in m.groups())
    return dt.timedelta(weeks=w, days=d, hours=h, minutes=mi, seconds=s)


def read(text):
    lines = unfold(text)
    own, end = event_lines(lines)
    at = {}
    for i in own:
        at.setdefault(split(lines[i])[0], i)
    if "DTSTART" not in at:
        raise Refused("This event has no start")
    start = parse(*split(lines[at["DTSTART"]])[1:])
    if "DTEND" in at:
        stop = parse(*split(lines[at["DTEND"]])[1:])
    elif "DURATION" in at:
        stop = start + duration(split(lines[at["DURATION"]])[2])
    else:
        stop = start if isinstance(start, dt.datetime) else start + dt.timedelta(days=1)
    return lines, at, end, start, stop


def describe(text):
    lines, at, _, start, stop = read(text)
    timed = isinstance(start, dt.datetime)

    def value(name):
        return unescape(split(lines[at[name]])[2]) if name in at else ""
    return {"title": value("SUMMARY"), "place": value("LOCATION"), "date": start.strftime("%d/%m/%Y"),
            "start": start.strftime("%H:%M") if timed else "", "end": stop.strftime("%H:%M") if timed else "",
            "allDay": not timed, "repeats": "RRULE" in at or "RDATE" in at, "guests": "ATTENDEE" in at}


def day(v):
    try:
        return dt.datetime.strptime(v.strip(), "%d/%m/%Y").date()
    except ValueError:
        raise Refused("The date is day/month/year, like 23/12/2026") from None


def clock(v):
    m = re.fullmatch(r"(\d{1,2})(?:[:hH](\d{2})?)?", v.strip())
    if not m or int(m[1]) > 23 or int(m[2] or 0) > 59:
        raise Refused("The time is hours:minutes, like 13:00")
    return dt.time(int(m[1]), int(m[2] or 0))


def apply(text, change, now=None):
    """The event with `change` (title, place, date, start, end: only the ones given) in it."""
    lines, at, end, start, stop = read(text)
    if "ATTENDEE" in at:
        raise Refused("It has guests: change it on the iPhone or in the webmail")
    moving = {k: v for k, v in change.items() if k in ("date", "start", "end")}
    if moving and ("RRULE" in at or "RDATE" in at):
        raise Refused("It repeats: change its date on the iPhone or in the webmail")
    new, gone = [], set()

    def put(name, value, params=None):
        if name in at:
            lines[at[name]] = name + (split(lines[at[name]])[1] if params is None else params) + ":" + value
        else:
            new.append(name + (params or "") + ":" + value)

    if "title" in change:
        if not change["title"].strip():
            raise Refused("The title is empty")
        put("SUMMARY", escape(change["title"].strip()))
    if "place" in change:
        put("LOCATION", escape(change["place"].strip()))
        gone |= {at[n] for n in PLACE_EXTRAS if n in at}
    if moving:
        params, value = split(lines[at["DTSTART"]])[1:]
        first = day(change["date"]) if "date" in change else (start.date() if isinstance(start, dt.datetime) else start)
        if isinstance(start, dt.datetime):
            days = stop.date() - start.date()
            a = dt.datetime.combine(first, clock(change["start"]) if "start" in change else start.time())
            b = dt.datetime.combine(first + days, clock(change["end"]) if "end" in change else stop.time())
            if "start" in change and "end" not in change:
                b = a + (stop - start)                      # a later start moves the event, it does not shrink it
            elif b < a:
                b += dt.timedelta(days=1)                    # past midnight
        else:
            if "start" in change or "end" in change:
                raise Refused("It lasts all day: give it a time on the iPhone or in the webmail")
            a, b = first, first + (stop - start)
        put("DTSTART", written(params, value, a))
        if "DTEND" in at:
            p, v = split(lines[at["DTEND"]])[1:]
            put("DTEND", written(p, v, b))
        else:
            put("DTEND", written(params, value, b), params)
            if "DURATION" in at:
                gone.add(at["DURATION"])
    stamp = (now or dt.datetime.now(dt.timezone.utc)).strftime("%Y%m%dT%H%M%SZ")
    put("LAST-MODIFIED", stamp)
    put("DTSTAMP", stamp)
    old = split(lines[at["SEQUENCE"]])[2] if "SEQUENCE" in at else "0"
    put("SEQUENCE", str(int(old) + 1 if old.isdigit() else 1))
    lines[end:end] = new                                     # after every index above: they are all before it
    return "".join(fold(line) + "\r\n" for i, line in enumerate(lines) if i not in gone)


def create(uid, fields, now=None):
    """A new event: all day without a start, an hour long without an end. In UTC, so it needs no zone definition."""
    title = (fields.get("title") or "").strip()
    if not title:
        raise Refused("The title is empty")
    first = day(fields.get("date") or "")
    if fields.get("start"):
        a = dt.datetime.combine(first, clock(fields["start"]))
        b = dt.datetime.combine(first, clock(fields["end"])) if fields.get("end") else a + dt.timedelta(hours=1)
        if b < a:
            b += dt.timedelta(days=1)                        # past midnight
        when = ["DTSTART:" + written("", "Z", a), "DTEND:" + written("", "Z", b)]
    else:
        when = ["DTSTART;VALUE=DATE:" + written("", "", first),
                "DTEND;VALUE=DATE:" + written("", "", first + dt.timedelta(days=1))]
    stamp = (now or dt.datetime.now(dt.timezone.utc)).strftime("%Y%m%dT%H%M%SZ")
    place = (fields.get("place") or "").strip()
    lines = ["BEGIN:VCALENDAR", "VERSION:2.0", "PRODID:-//BArch//Calendar//EN", "BEGIN:VEVENT", "UID:" + uid,
             "DTSTAMP:" + stamp, "CREATED:" + stamp, "LAST-MODIFIED:" + stamp, "SEQUENCE:0", *when,
             "SUMMARY:" + escape(title), *(["LOCATION:" + escape(place)] if place else []),
             "END:VEVENT", "END:VCALENDAR"]
    return "".join(fold(line) + "\r\n" for line in lines)


# ---- the server ----

class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *_):
        return None                                          # the password only goes to the address given


def ask(method, href, body=None, etag=None):
    """The answer's text and ETag. A write carries the version it replaces; without one it only creates."""
    refused = os.path.join(DIR, "refused")
    if os.path.exists(refused):
        raise Refused("The server refused the password: run barch calendar connect")
    conf = configparser.RawConfigParser()
    conf.read(os.path.join(DIR, "config"))
    remote = conf["storage mail_remote"]
    with open(os.path.join(DIR, "password"), encoding="utf-8") as f:
        secret = json.loads(remote["username"]) + ":" + f.read()
    req = urllib.request.Request(urllib.parse.urljoin(json.loads(remote["url"]).rstrip("/") + "/", href), method=method,
                                 data=body.encode() if body else None)
    req.add_header("Authorization", "Basic " + base64.b64encode(secret.encode()).decode())
    if body:
        req.add_header("Content-Type", "text/calendar; charset=utf-8")
    if etag:
        req.add_header("If-Match", etag)
    elif method != "GET":
        req.add_header("If-None-Match", "*")
    try:
        with urllib.request.build_opener(NoRedirect).open(req, timeout=20) as r:
            return r.read().decode(), r.headers.get("ETag")
    except urllib.error.HTTPError as e:
        if e.code in (401, 403):
            with open(refused, "w", encoding="utf-8"):
                pass
            raise Refused("The server refused the password: run barch calendar connect") from None
        if e.code in (404, 412):
            raise Refused("It changed on the server meanwhile: open it again") from None
        raise Refused(f"The server answered {e.code}") from None
    except OSError:
        raise Refused("The mail server is out of reach") from None


def row(uid):
    if os.path.exists(STATUS):
        with sqlite3.connect(f"file:{STATUS}?mode=ro", uri=True) as db:
            found = db.execute("SELECT href_a, etag_a FROM status WHERE ident = ?", (uid,)).fetchone()
        if found and found[0]:
            return found
    raise Refused("It is not in the mail server's calendar: only those are edited here")


def main():
    p = argparse.ArgumentParser(prog="barch calendar")
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("event").add_argument("uid")
    e = sub.add_parser("edit")
    e.add_argument("uid")
    sub.add_parser("delete").add_argument("uid")
    for action in (e, sub.add_parser("new")):
        for name in ("title", "date", "start", "end", "place"):
            action.add_argument("--" + name)
    a = p.parse_args()
    try:
        if a.cmd == "new":
            uid = str(uuid.uuid4()).upper()
            ask("PUT", uid + ".ics", create(uid, vars(a)))
            print(json.dumps({"ok": True, "uid": uid}))
            return 0
        href, known = row(a.uid)
        text, etag = ask("GET", href)
        if a.cmd == "event":
            print(json.dumps({"ok": True, "current": etag == known, **describe(text)}, ensure_ascii=False))
            return 0
        if not etag or etag != known:
            raise Refused("It changed on the server meanwhile: open it again")
        if a.cmd == "delete":
            if describe(text)["guests"]:                     # the server would write to them
                raise Refused("It has guests: delete it on the iPhone or in the webmail")
            ask("DELETE", href, etag=etag)
            print(json.dumps({"ok": True}))
            return 0
        change = {k: v for k in ("title", "date", "start", "end", "place") if (v := getattr(a, k)) is not None}
        if not change:
            raise Refused("Nothing to change")
        ask("PUT", href, apply(text, change), etag)
        print(json.dumps({"ok": True}))
        return 0
    except Refused as err:
        print(json.dumps({"ok": False, "error": str(err)}, ensure_ascii=False))
        return 1


if __name__ == "__main__":
    sys.exit(main())
