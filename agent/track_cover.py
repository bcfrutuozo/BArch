#!/usr/bin/env python3
"""The cover of what the iPhone plays: Apple's media service (what BlueFerry reads) sends no picture, but an album of the
NAS's library, as Plexamp's are, has one there. Used by the bar's media panel (quickshell/media/MediaWidget.qml).

    track_cover.py <artist> <album> <title>     prints the path of the picture; nothing when the library has no such album

What Spotify plays on the phone has the cover Spotify shows, when it is connected (spotify.py). Else the library is asked first: the album is looked for in the Player's catalog (~/.cache/barch/player/catalog.json) and, newer than that copy, by its
folder's name. The picture comes from the pipeline's API (address and token in ~/.config/barch/music.json) and is kept
in ~/.cache/barch/media-art. An album that is not there (Spotify's, say) is asked of two public catalogs that want no key,
Apple's and Deezer's: the artist's and the album's names are all they are told, and a cover counts only when both match.
"""
import hashlib
import json
import os
import re
import subprocess
import sys
import unicodedata
import urllib.parse
import urllib.request
from pathlib import Path

import phone_seek
import spotify

CATALOG = Path.home() / ".cache/barch/player/catalog.json"
CONFIG = Path.home() / ".config/barch/music.json"
ART = Path.home() / ".cache/barch/media-art"


def plain(s: str) -> str:
    """Letters and digits only, no accents and no [Remastered] or (Deluxe Edition) at the end."""
    s = re.sub(r"(\s*[\[(][^\])]*[\])])+\s*$", "", s) or s
    s = unicodedata.normalize("NFKD", s.casefold().replace("&", "and"))
    return "".join(c for c in s if c.isalnum())


def find(albums: list, artist: str, album: str, title: str) -> str | None:
    """The folder of the album: by its name and artist, by its name and one of its tracks (a guest's track, a compilation)."""
    if not plain(album):
        return None
    named = [a for a in albums if plain(a.get("album", "")) == plain(album) and a.get("cover")]
    exact = lambda a: a["album"].casefold() != album.casefold()          # the edition asked for before the others
    by = sorted((a for a in named if plain(a.get("artist", "")) == plain(artist)), key=exact)
    has = sorted((a for a in named if any(plain(t.get("title", "")) == plain(title) for t in a.get("tracks", []))), key=exact)
    both = [a for a in by if a in has]
    found = both or by or has
    return found[0]["folder"] if found else None


def asked(url: str, **query: str) -> dict:
    with urllib.request.urlopen(url + "?" + urllib.parse.urlencode(query), timeout=6) as r:
        return json.loads(r.read(4_000_000))


def same(ours: str, theirs: str) -> bool:
    """The same artist, "A, B" or "A & B" included: one of the names is the other's."""
    names = lambda s: {plain(n) for n in [s, *re.split(r",|&| feat\.? | x ", s)]} - {""}
    return bool(names(ours) & names(theirs))


def pick(found: list, artist: str, album: str) -> str | None:
    """(artist, album, address) of each: the album by its exact name, else another edition of it."""
    good = [f for f in found if same(artist, f[0]) and plain(f[1]) == plain(album) and f[2]]
    good.sort(key=lambda f: f[1].casefold() != album.casefold())
    return good[0][2] if good else None


def itunes(artist: str, album: str) -> list:
    r = asked("https://itunes.apple.com/search", term=f"{artist} {album}", entity="album", limit="15")
    return [(a.get("artistName", ""), re.sub(r" - (Single|EP)$", "", a.get("collectionName", "")),
             a.get("artworkUrl100", "").replace("100x100bb", "600x600bb")) for a in r.get("results", [])]


def deezer(artist: str, album: str) -> list:
    r = asked("https://api.deezer.com/search/album", q=f"{artist} {album}", limit="15")
    return [(a["artist"]["name"], a["title"], a.get("cover_xl") or "") for a in r.get("data", [])]


def online(artist: str, album: str) -> Path | None:
    kept = ART / hashlib.sha1(f"{plain(artist)}/{album.casefold()}".encode()).hexdigest()
    if kept.exists():
        return kept
    for source in (itunes, deezer):
        try:
            url = pick(source(artist, album), artist, album)
            if url and url.startswith("https://"):
                with urllib.request.urlopen(url, timeout=6) as r:
                    return keep(kept, r)
        except (OSError, ValueError, KeyError):
            continue
    return None


def from_spotify(title: str) -> Path | None:
    """Only when the phone says it is Spotify that plays: nobody else's songs are Spotify's to know."""
    if not spotify.connected() or phone_seek.status()["player"]["name"] != "Spotify":
        return None
    playing = spotify.now()
    if not playing or plain(playing["title"]) != plain(title) or not playing["cover"].startswith("https://"):
        return None
    kept = ART / hashlib.sha1(playing["cover"].encode()).hexdigest()
    if kept.exists():
        return kept
    with urllib.request.urlopen(playing["cover"], timeout=6) as r:
        return keep(kept, r)


def keep(kept: Path, r) -> Path | None:
    if not r.headers.get("Content-Type", "").startswith("image/"):
        return None
    data = r.read(20_000_000)
    ART.mkdir(parents=True, exist_ok=True)
    part = kept.with_name(f"{kept.name}.{os.getpid()}")
    part.write_bytes(data)
    part.replace(kept)
    return kept


def fetch(folder: str) -> Path | None:
    kept = ART / hashlib.sha1(folder.encode()).hexdigest()
    if kept.exists():
        return kept
    conf = json.loads(CONFIG.read_text())
    url = conf["url"].rstrip("/") + "/api/catalog/cover?folder=" + urllib.parse.quote(folder, safe="")
    with urllib.request.urlopen(urllib.request.Request(url, headers={"X-Barch-Token": conf.get("token", "")}), timeout=8) as r:
        return keep(kept, r)


def main(argv: list[str]) -> int:
    if len(argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    artist, album, title = argv
    try:
        path = from_spotify(title)
        if path:
            print(path)
            return 0
    except (OSError, ValueError, KeyError, TypeError, spotify.Refused, subprocess.SubprocessError):
        pass          # the other ways are left
    try:
        albums = json.loads(CATALOG.read_text()).get("albums", [])
    except (OSError, ValueError):
        albums = []
    if not plain(artist) or not plain(album):
        return 1
    try:
        path = fetch(find(albums, artist, album, title) or f"{artist}/{album}".replace(":", "_"))
    except (OSError, ValueError, KeyError):          # not in the library, or the NAS is away
        path = None
    path = path or online(artist, album)
    if path:
        print(path)
    return 0 if path else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
