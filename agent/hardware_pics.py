#!/usr/bin/env python3
"""barch hardware pictures: a brand or product-line logo for a part of the machine, not a photo of the
exact item - nobody's exact board, stick or disk has a reliable, unblocked photo online, and even an
exact-title match can carry the wrong variant's picture (a real case: Wikipedia's own photo for the
article "AMD Ryzen 9 9950X3D" was of a different, rare dual-die SKU). A logo has no such risk, and is
looked for once per brand or product line ever seen here, kept forever after, never asked again.
Entirely automatic: there is no way to set one by hand, so a brand not known here simply shows no picture.

Wikidata's own "logo image" property (P154) for the maker or the product line (Ryzen, Radeon, GeForce,
Micro-Star International...), fetched from Wikimedia Commons - a clean, official mark, chosen by hand once
per brand (WIKIDATA_SUBJECTS) rather than found by a loose search, since a short brand name such as "MSI"
can match an unrelated item. G.Skill has no logo on Wikidata, so its own site's header logo is fetched
directly instead (gskill.com answers a plain request, unlike most makers' sites).

A maker's own product page has no free, keyless search API, and scraping a search engine for it was tried
and dropped: DuckDuckGo's html endpoint challenges every automated request, Bing does not reliably find the
exact product page, and TechPowerUp's own robots.txt forbids automated scraping outright (it names AI/ML
data mining by name).

    hardware_pics.py resolve --vendor V --model M --kind K   the cached logo for this brand or line: from
                                                              the manifest if it is already there, else
                                                              looked for. Prints {"ok": bool, "path": "..."}

~/.local/share/barch/hardware-pics/ (never in the repo, it is public): the pictures themselves and
manifest.json, {key: {"file": "...", "url": "...", "subject": "...", "at": unix time}}, one entry per
brand or product line, shared by every part of it.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

STATE = Path.home() / ".local/share/barch/hardware-pics"
MANIFEST = STATE / "manifest.json"
UA = "BArchHardwarePics/1.0 (personal, local use; https://github.com/bcfrutuozo/BArch)"

# A family word found in the model wins over the bare vendor name (AMD Ryzen 9 9950X3D gets the Ryzen
# badge, not the plain AMD one). Checked against the model, lower case, in this order.
FAMILY_WORDS = ["ryzen", "epyc", "athlon", "radeon", "geforce", "windows"]

# Brand or product line -> the Wikidata item whose own P154 ("logo image") is the right mark. Picked and
# checked by hand once per brand, never searched blindly: a loose search for a short name like "MSI" can
# land on an unrelated item.
WIKIDATA_SUBJECTS = {
    "ryzen": "Ryzen",
    "epyc": "Epyc",
    "athlon": "Athlon (CPU)",
    "radeon": "Radeon",
    "geforce": "GeForce",
    "intel core": "Intel Core",
    "intel arc": "Intel Arc",
    "windows": "Microsoft Windows",
    "amd": "AMD",
    "intel": "Intel",
    "nvidia": "Nvidia",
    "microsoft": "Microsoft",
    "arch linux": "Arch Linux",
    "micro-star": "Micro-Star International",
    "msi": "Micro-Star International",
    "asustek": "Asus",
    "asus": "Asus",
    "gigabyte": "Gigabyte Technology",
    "asrock": "ASRock",
    "g.skill": "G.Skill",
    "gskill": "G.Skill",
    "corsair": "Corsair Gaming",
    "kingston": "Kingston Technology",
    "samsung": "Samsung Electronics",
    "sk hynix": "SK Hynix",
    "hynix": "SK Hynix",
    "micron": "Micron Technology",
    "crucial": "Micron Technology",
    "adata": "Adata Technology",
    "team group": "Team Group",
    "western digital": "Western Digital",
    "wd_black": "Western Digital",
    "wd black": "Western Digital",
    "sandisk": "Sandisk",
    "seagate": "Seagate Technology",
    "toshiba": "Toshiba",
    "kioxia": "Kioxia",
    "dell": "Dell Inc.",
    "realtek": "Realtek",
    "aquantia": "Aquantia Corporation",
    "marvell": "Marvell Technology",
    "logitech": "Logitech",
    "nzxt": "NZXT",
    "pny": "PNY Technologies",
    "microchip": "Microchip Technology",
    "foxconn": "Foxconn",
    "hon hai": "Foxconn",
    "apple": "Apple Inc.",
}

# A brand with no logo on Wikidata: fetched straight from its own site instead.
DIRECT_LOGOS = {
    "g.skill": "https://www.gskill.com/styles/images/common/logo.png",
    "gskill": "https://www.gskill.com/styles/images/common/logo.png",
}


def slug(text: str) -> str:
    return re.sub(r"-+", "-", re.sub(r"[^a-z0-9]+", "-", text.lower())).strip("-")


def logo_subject(vendor: str, model: str, kind: str) -> str | None:
    """The brand or product line this part's logo should come from, or None for nothing recognised."""
    v, m = (vendor or "").strip().lower(), (model or "").strip().lower()
    for word in FAMILY_WORDS:
        if word in m:
            return word
    if kind == "gpu" and "intel" in v and "arc" in m:
        return "intel arc"
    if kind == "cpu" and "intel" in v and "core" in m:
        return "intel core"
    for key in WIKIDATA_SUBJECTS:
        if key and key in v:
            return key
    for key in WIKIDATA_SUBJECTS:
        if key and key in m:
            return key
    return v or None


def load_manifest() -> dict:
    if not MANIFEST.exists():
        return {}
    try:
        return json.loads(MANIFEST.read_text())
    except (json.JSONDecodeError, OSError):
        return {}


def save_manifest(manifest: dict) -> None:
    STATE.mkdir(parents=True, exist_ok=True)
    MANIFEST.write_text(json.dumps(manifest, indent=2, sort_keys=True))


def fetch_json(url: str, timeout: float = 8) -> dict:
    req = urllib.request.Request(url, headers={"User-Agent": UA})
    with urllib.request.urlopen(req, timeout=timeout) as r:          # noqa: S310 (Wikidata's own API)
        return json.loads(r.read())


def fetch_bytes(url: str, timeout: float = 8) -> bytes:
    req = urllib.request.Request(url, headers={"User-Agent": UA})
    with urllib.request.urlopen(req, timeout=timeout) as r:          # noqa: S310
        return r.read()


def find_wikidata_logo(subject: str) -> tuple[str, str] | None:
    """(page url, image url) of `subject`'s own logo image (Wikidata's P154), or None."""
    try:
        hits = fetch_json(
            "https://www.wikidata.org/w/api.php?action=wbsearchentities&language=en&format=json&limit=1&search="
            + urllib.parse.quote(subject)
        ).get("search", [])
        if not hits:
            return None
        qid = hits[0]["id"]
        claims = fetch_json(
            f"https://www.wikidata.org/w/api.php?action=wbgetclaims&format=json&property=P154&entity={qid}"
        ).get("claims", {}).get("P154", [])
        if not claims:
            return None
        filename = claims[0]["mainsnak"]["datavalue"]["value"]
        info = fetch_json(
            "https://commons.wikimedia.org/w/api.php?action=query&format=json&prop=imageinfo&iiprop=url&titles="
            + urllib.parse.quote("File:" + filename)
        )
        for page in info.get("query", {}).get("pages", {}).values():
            for ii in page.get("imageinfo", []):
                if url := ii.get("url"):
                    return "https://www.wikidata.org/wiki/" + qid, url
    except (urllib.error.URLError, OSError, TimeoutError, json.JSONDecodeError, KeyError, IndexError):
        return None
    return None


def find_logo(subject_key: str) -> tuple[str, str] | None:
    """(page url, image url) for a key of WIKIDATA_SUBJECTS or DIRECT_LOGOS, or None."""
    if direct := DIRECT_LOGOS.get(subject_key):
        return direct, direct
    wikidata_subject = WIKIDATA_SUBJECTS.get(subject_key)
    if not wikidata_subject:
        return None
    return find_wikidata_logo(wikidata_subject)


def resolve(vendor: str, model: str, kind: str) -> dict:
    if not model.strip():
        return {"ok": False}
    subject_key = logo_subject(vendor, model, kind)
    if not subject_key:
        return {"ok": False}
    key = slug(subject_key)
    manifest = load_manifest()
    entry = manifest.get(key)
    if entry and Path(entry["file"]).exists():
        return {"ok": True, "path": entry["file"]}
    found = find_logo(subject_key)
    if not found:
        return {"ok": False}
    page, image_url = found
    ext = Path(urllib.parse.urlparse(image_url).path).suffix or ".png"
    try:
        data = fetch_bytes(image_url)
    except (urllib.error.URLError, OSError, TimeoutError):
        return {"ok": False}
    STATE.mkdir(parents=True, exist_ok=True)
    dest = STATE / f"{key}{ext}"
    dest.write_bytes(data)
    manifest[key] = {"file": str(dest), "url": page, "subject": subject_key, "at": time.time()}
    save_manifest(manifest)
    return {"ok": True, "path": str(dest)}


def main(argv: list[str]) -> int:
    p = argparse.ArgumentParser()
    sub = p.add_subparsers(dest="cmd", required=True)
    r = sub.add_parser("resolve")
    r.add_argument("--vendor", default="")
    r.add_argument("--model", required=True)
    r.add_argument("--kind", default="")
    a = p.parse_args(argv)
    out = resolve(a.vendor, a.model, a.kind)
    print(json.dumps(out))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
