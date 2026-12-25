#!/usr/bin/env python3
"""barch-voice: voice commands and dictation, in Brazilian Portuguese (or any language whisper knows:
`voice.py language <code>`, the bar's microphone panel).

Super+B starts listening to a command and Super+B again ends it; nothing said outside of that (or of
a dictation) is looked at. What was said takes one of three ways:
  1. commands.json, a table of intents for the usual commands (no AI, no credits);
  2. `claude -p` for what the table does not know: he does it, or answers, in one sentence;
  3. real work (Claude tells, or the sentence starts with "agente, ..."): a terminal with Claude Code in
     the right folder, already working on what was said.
What cannot be undone waits for a confirmation window. Everything else runs on this machine: PipeWire
capture (pw-record), whisper.cpp for the words (GPU through ggml-cuda when installed), Piper for the
spoken answers (a notification without it).

    voice.py                 the daemon (barch-voice.service)
    voice.py status          what it is doing (JSON)
    voice.py run "texto"     handle a sentence as if it had been heard
    voice.py say "texto"     speak
    voice.py command [start|stop|toggle|cancel]   a voice command (Super+B)
    voice.py confirm yes|no [id]                  answer the confirmation window
    voice.py reload|stop
    voice.py language [code]  the language it listens and answers in (pt, en, auto…); languages lists them
    voice.py match "texto"   which intent a sentence hits and what it would run (offline, runs nothing)
    voice.py dictate [start|stop|toggle|cancel]   dictation (Super+D): what is said is typed in the focused window
    voice.py dictation-language [code|follow]     its language; follow = the one the commands use

State for the bar: ~/.local/state/barch/voice/state.json (the bar watches it); control socket:
$XDG_RUNTIME_DIR/barch-voice.sock (newline-delimited JSON). Settings: config.json next to this
file; intents: commands.json; the prompt of the Claude fallback: fallback.md; the languages and
their Piper voices: languages.json (the choice is kept in ~/.local/state/barch/voice/language).

Dictation: Super+D starts recording the whole microphone and Super+D
again ends it (so does a pause of dictation_end_ms, when set); whisper transcribes all of it at once
in the dictation language (the voice language unless one is set) and the text is typed into the focused
window (typist.py) and copied to the clipboard (dictation_output).

Only Portuguese has the command table: in any other language the sentence goes, as whisper wrote
it, to Claude, who answers in that language with that language's Piper voice (downloaded the
first time the language is picked; a language without one answers in a notification).
"""
from __future__ import annotations

import difflib
import glob
import importlib.util
import io
import json
import math
import os
import re
import shutil
import signal
import socket
import struct
import subprocess
import sys
import threading
import time
import unicodedata
import wave
from datetime import datetime
from pathlib import Path

try:
    import numpy as np
except ImportError:  # pragma: no cover - numpy is in packages/pacman.txt
    np = None

HERE = Path(__file__).resolve().parent
HOME = Path.home()
STATE_DIR = Path(os.environ.get("XDG_STATE_HOME", HOME / ".local/state")) / "barch/voice"
RUNTIME = Path(os.environ.get("XDG_RUNTIME_DIR", f"/run/user/{os.getuid()}"))
SOCKET = RUNTIME / "barch-voice.sock"
STATE_FILE = STATE_DIR / "state.json"
UNMATCHED = STATE_DIR / "unmatched.log"
LANG_FILE = STATE_DIR / "language"
DICT_LANG_FILE = STATE_DIR / "dictation-language"     # a code, or "follow" (the voice language)


def load_languages() -> dict:
    """languages.json → {code: entry}, in its order (auto first)."""
    try:
        doc = json.loads((HERE / "languages.json").read_text())
        return {e["code"]: e for e in doc.get("languages", [])}
    except (OSError, json.JSONDecodeError, KeyError):
        return {"pt": {"code": "pt", "name": "Portuguese", "native": "Português", "voice": "pt_BR-faber-medium", "latin": True}}


LANGUAGES = load_languages()
LANG_BY_NAME = {e["name"].lower(): c for c, e in LANGUAGES.items()}   # whisper's detected_language → code

# what the daemon itself says when something fails: Portuguese, and English for every other language
MESSAGES = {
    "pt": {"slow": "O Claude demorou demais.", "noanswer": "O Claude não respondeu.", "login": "A sessão do Claude expirou. Faça login de novo.",
           "failed": "O Claude não conseguiu.", "unknown": "Não entendi.", "cancel": "Cancelado.", "confirm": "Confirma?"},
    "en": {"slow": "Claude took too long.", "noanswer": "Claude did not answer.", "login": "Claude's session expired. Log in again.",
           "failed": "Claude could not do it.", "unknown": "I did not understand.", "cancel": "Cancelled.", "confirm": "Confirm?"},
}


def msg(lang: str, key: str) -> str:
    return MESSAGES.get(lang, MESSAGES["en"])[key]


# a yes or a no to "Confirm?" in any language: normalized (Latin letters) or as written
YES = re.compile(r"(sim|confirma|confirmo|pode|isso|vai|bora|yes|yeah|yep|sure|ok|okay|claro|do it|go ahead|si|oui|ja|jawohl|"
                 r"tak|da|ano|igen|evet|ndio|kylla|jah)( .*)?")
NO = re.compile(r"(nao|cancela|cancelar|deixa|esquece|para|no|nope|cancel|stop|non|nein|nie|ne ?ne|hayir|nej|ei|nu)( .*)?")
YES_RAW = ("да", "так", "是", "好", "对", "はい", "うん", "네", "예", "응", "نعم", "بله", "हाँ", "हां", "כן", "ναι", "ใช่", "có", "evet")
NO_RAW = ("нет", "ні", "不", "不是", "いいえ", "아니", "아니요", "لا", "نه", "नहीं", "לא", "όχι", "ไม่", "không")


def yes_no(text: str) -> bool | None:
    raw = text.strip().lower().strip(" ,.!?。、！？")
    if any(raw.startswith(w) for w in YES_RAW):
        return True
    if any(raw.startswith(w) for w in NO_RAW):
        return False
    t = normalize(text)
    if NO.fullmatch(t) and not YES.fullmatch(t):
        return False
    if YES.fullmatch(t):
        return True
    return None
HISTORY = STATE_DIR / "history.log"
BARCH = HOME / ".local/bin/barch"
RATE = 16000
FRAME = 320                      # 20 ms at 16 kHz
BYTES_PER_FRAME = FRAME * 2      # s16

DEFAULTS = {
    "context_s": 90,             # how long the last command counts for "mais", "menos", "de novo"
    "launch_wait_s": 12,         # how long to watch for the window of an app just opened
    "vad_floor_mult": 4.0,
    "vad_min_rms": 220,
    "vad_start_frames": 4,
    "utterance_min_ms": 350,
    "mic_target": "",            # PipeWire node name/serial; empty = default source
    "whisper_model": "",         # path; empty = first found in whisper_model_search
    "whisper_model_search": [
        "/usr/share/whisper.cpp-model-large-v3-turbo-q5_0/ggml-large-v3-turbo-q5_0.bin",
        "/usr/share/whisper.cpp-model-large-v3-turbo/ggml-large-v3-turbo.bin",
        "/usr/share/whisper.cpp/models/ggml-large-v3-turbo-q5_0.bin",
        "/usr/share/whisper.cpp/models/*.bin",
        "~/.local/share/whisper.cpp/models/*.bin",
        "~/.local/share/barch-voice/models/*.bin",
        "/usr/share/whisper.cpp-model-*/*.bin",
    ],
    "whisper_port": 18791,
    "whisper_threads": 4,
    # Empty on purpose: whisper writes the prompt itself back when it hears only noise, so a prompt with
    # commands in it runs them.
    "whisper_prompt": "",
    "tts_voice": "pt_BR-faber-medium",
    "tts_dir": "~/.local/share/piper",
    "tts_speed": 1.0,
    "confirm_sound": True,
    "claude": True,
    "claude_model": "claude-sonnet-5-5",
    "claude_timeout_s": 120,
    "claude_tools": [
        "Bash(barch *)", "Bash(hyprctl *)", "Bash(uwsm app *)", "Bash(qs ipc *)", "Bash(wpctl *)",
        "Bash(playerctl *)", "Bash(xdg-open *)", "Bash(systemctl --user *)",
        "Bash(loginctl *)", "Bash(date *)", "Bash(cat *)", "Bash(ls *)", "Bash(df *)", "Bash(free *)",
        "Bash(checkupdates *)", "Bash(khal *)", "Read", "Glob", "Grep",
    ],
    "project_roots": ["~/Source", "~/Projects", "~/BArch"],
    "terminal": "foot",
    "agent_dir": "~/BArch",      # where an agent opens when what was said names no project
    "command_max_s": 300,        # a forgotten Super+B ends here
    "confirm_s": 60,             # how long the confirmation window waits
    # dictation (Super+D): ends after this much silence once speech was heard, gives up when nothing
    # is said in dictation_wait_s (0 = never, only Super+D ends it, as in control/dictation), stops
    # at dictation_max_s; output: "type", "clipboard" or "both"
    "dictation_end_ms": 0,
    "dictation_wait_s": 0,
    "dictation_max_s": 1800,
    "dictation_output": "both",
    "dictation_prompt": "",      # words whisper should spell your way (names, jargon)
    "debug": False,
}

NUMBERS = {
    "zero": 0, "um": 1, "uma": 1, "dois": 2, "duas": 2, "tres": 3, "quatro": 4, "cinco": 5, "seis": 6,
    "sete": 7, "oito": 8, "nove": 9, "dez": 10, "onze": 11, "doze": 12, "treze": 13, "quatorze": 14,
    "catorze": 14, "quinze": 15, "vinte": 20, "trinta": 30, "quarenta": 40, "cinquenta": 50,
    "sessenta": 60, "setenta": 70, "oitenta": 80, "noventa": 90, "cem": 100,
}
COUNTRIES = {
    "brasil": "BR", "brazil": "BR", "argentina": "AR", "chile": "CL", "uruguai": "UY", "colombia": "CO", "peru": "PE",
    "mexico": "MX", "estados unidos": "US", "eua": "US", "america": "US", "canada": "CA", "alemanha": "DE",
    "franca": "FR", "espanha": "ES", "portugal": "PT", "italia": "IT", "inglaterra": "GB", "reino unido": "GB",
    "londres": "GB", "irlanda": "IE", "holanda": "NL", "paises baixos": "NL", "belgica": "BE", "suica": "CH",
    "austria": "AT", "suecia": "SE", "noruega": "NO", "dinamarca": "DK", "finlandia": "FI", "islandia": "IS",
    "polonia": "PL", "republica tcheca": "CZ", "tchequia": "CZ", "hungria": "HU", "romenia": "RO", "grecia": "GR",
    "turquia": "TR", "ucrania": "UA", "russia": "RU", "japao": "JP", "coreia": "KR", "coreia do sul": "KR",
    "china": "CN", "hong kong": "HK", "taiwan": "TW", "singapura": "SG", "india": "IN", "australia": "AU",
    "nova zelandia": "NZ", "africa do sul": "ZA", "egito": "EG", "israel": "IL", "emirados": "AE", "dubai": "AE",
    "tailandia": "TH", "vietna": "VN", "indonesia": "ID", "filipinas": "PH", "malasia": "MY", "luxemburgo": "LU",
    "venezuela": "VE", "panama": "PA", "costa rica": "CR", "cuba": "CU", "jamaica": "JM", "marrocos": "MA",
}
FILLERS = [
    "por favor", "por gentileza", "pra mim", "para mim", "voce pode", "voce poderia", "pode", "poderia",
    "quero que voce", "quero que", "eu quero", "queria", "me", "ai", "entao", "e ai", "oh", "ei", "hey",
]


def log(*a):
    print(datetime.now().strftime("%H:%M:%S"), *a, file=sys.stderr, flush=True)


# What whisper writes when there is no speech (noise, breathing, the tail of a sentence): never a command.
HALLUCINATIONS = {
    "obrigado", "obrigada", "tchau", "e ai", "legendas pela comunidade amara org", "amara org",
    "legendas", "inscreva-se", "inscreva se no canal", "ate a proxima", "ate mais",
    "thank you", "thanks", "thanks for watching", "thank you for watching", "bye", "you",
}

# Words whisper spells its own way → what commands.json and the aliases use.
SYNONYMS = [
    (r"\bh[iy]per ?land\b", "hyprland"),
    (r"\bquick ?shell\b", "quickshell"),
    (r"\bcl[ao]ude?\b", "claude"),
]


# "coloca ele no workspace dois", "fecha isso": the pronoun is the last window we touched or opened.
PRONOUNS = re.compile(r"\b(nele|nela|ele|ela|esse|essa|isso|isto)\b")
# intents whose target is the focused window: the window becomes "ele" for the next sentence
WINDOW_INTENTS = {"window-close", "window-fullscreen", "window-float", "window-minimize", "window-pin",
                  "window-swap", "workspace-move", "scratchpad-move", "focus-named"}


def normalize(text: str) -> str:
    t = unicodedata.normalize("NFD", text.lower())
    t = "".join(c for c in t if unicodedata.category(c) != "Mn")
    t = re.sub(r"[^a-z0-9%+\- ]+", " ", t)
    return re.sub(r"\s+", " ", t).strip()


# "agente, arruma o widget do clima": straight to a terminal, whatever Claude would have made of it. whisper
# writes "a gente" for "agente"; that one counts only with a pause after it ("a gente precisa..." is speech).
AGENT_RES = [
    re.compile(r"^\W*(?:(?:o|um|ao)\s+)?(?:agente\b[\s,:.;-]*|a gente\s*[,:.;-]\s*)(?P<task>\S.*)$", re.I | re.S),
    re.compile(r"^\W*(?:pede|peça|peca|manda|fala|diz|abre um agente)\s+(?:(?:pro|para o|pra o|ao|a um)\s+agente\s+)?"
               r"(?:para|pra|e)\s+(?P<task>\S.*)$", re.I | re.S),
]
# what an agent is only handed after the confirmation window (over normalized text)
DESTRUCTIVE = re.compile(r"\b(apag\w*|delet\w*|exclu\w*|remov\w*|elimin\w*|desinstal\w*|sobrescrev\w*|zera\w*|"
                         r"format\w* (o |a )?(disco|hd|ssd|pendrive|particao|computador|pc)|"
                         r"remove|erase|wipe|uninstall|overwrite|rm)\b")
AGENT_NOTE = ("(Said by voice on this desktop: a word may be misheard. Start working on it now. Ask me before "
              "deleting, overwriting or publishing anything.)")


def agent_task(raw: str) -> str | None:
    """The task of a sentence that asks for the agent by name, as whisper wrote it; None for any other."""
    text = raw.strip()
    m = AGENT_RES[0].match(text)
    if not m and re.search(r"\bagente\b", text, re.I):
        m = AGENT_RES[1].match(text)
    task = m.group("task").strip() if m else ""
    return task if len(task.split()) >= 2 else None


def fix_names(t: str) -> str:
    for pat, to in SYNONYMS:
        t = re.sub(pat, to, t)
    return t


def strip_fillers(t: str) -> str:
    changed = True
    while changed:
        changed = False
        for f in FILLERS:
            if t.startswith(f + " "):
                t = t[len(f) + 1:]
                changed = True
            if t.endswith(" " + f):
                t = t[: -len(f) - 1]
                changed = True
    return t


def number_from(word: str) -> int | None:
    w = normalize(word)
    if w.isdigit():
        return int(w)
    total, found = 0, False
    for part in w.replace(" e ", " ").split():
        if part in NUMBERS:
            total += NUMBERS[part]
            found = True
        elif part.isdigit():
            total += int(part)
            found = True
    return total if found else None


def fuzzy(name: str, candidates: dict[str, str], cutoff=0.6) -> str | None:
    """candidates: normalized label → value. Exact, then substring, then closest."""
    q = normalize(name)
    if not q:
        return None
    if q in candidates:
        return candidates[q]
    subs = [k for k in candidates if q in k or k in q]
    if subs:
        return candidates[min(subs, key=lambda k: abs(len(k) - len(q)))]
    close = difflib.get_close_matches(q, list(candidates), n=1, cutoff=cutoff)
    return candidates[close[0]] if close else None


def atomic_write(path: Path, data: str):
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_text(data)
    tmp.replace(path)


def run(cmd: list[str], timeout=20, **kw) -> subprocess.CompletedProcess:
    return subprocess.run(cmd, capture_output=True, text=True, timeout=timeout, **kw)


def spawn(cmd: list[str], cwd: str | None = None):
    """Start a desktop program detached from the daemon (own session, no inherited pipes)."""
    subprocess.Popen(cmd, cwd=cwd, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                     stderr=subprocess.DEVNULL, start_new_session=True)


def read_exact(f, n: int) -> bytes | None:
    """n bytes from a pipe, or None at EOF."""
    chunks = []
    got = 0
    while got < n:
        b = f.read(n - got)
        if not b:
            return None
        chunks.append(b)
        got += len(b)
    return b"".join(chunks)


DICT_TAIL_FRAMES = 8             # recorded after the shortcut: the end of the last word is still on its way


def dictation_end(stop: str, tail: int, speech: int, silence: int, frames: int, start: int,
                  end: int, wait: int, most: int) -> str:
    """Does the recording (a dictation, a command) end at this frame? "" (no), "stop" (asked for), "pause", "max" or "cancel".
    All counts in frames; `tail`: since it was asked to stop; end/wait 0 = never by itself."""
    if stop == "cancel":
        return "cancel"
    if stop:
        return "stop" if tail >= DICT_TAIL_FRAMES else ""
    if end and speech >= start and silence >= end:
        return "pause"                              # he stopped talking
    if wait and speech < start and frames >= wait:
        return "cancel"                             # nothing was said
    return "max" if frames >= most else ""


def type_text(text: str) -> bool:
    """Type in the focused window: typist.py (1 ms a character), or wtype (4 ms) when it cannot."""
    for cmd, stdin in ((["python3", "-I", str(Path(__file__).resolve().parent / "typist.py")], text),
                       (["wtype", "--", text], None)):
        try:
            r = run(cmd, timeout=max(20, len(text) // 20), input=stdin)
        except subprocess.TimeoutExpired:
            log(f"dictation: {cmd[0]} timed out")
            return False                    # part of the text may be there already: never type it twice
        except OSError as e:
            log(f"dictation: {cmd[0]} failed:", e)
            continue
        if r.returncode == 0:
            return True
        log("dictation: text not typed:", r.stderr.strip()[-200:])
        if r.returncode == 3:
            return False                    # a modifier is down: wtype would run shortcuts too
    return False


def wav_bytes(pcm: bytes) -> bytes:
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(pcm)
    return buf.getvalue()


# ---------------------------------------------------------------- speech to text

class Whisper:
    """whisper.cpp: whisper-server kept warm when it exists, whisper-cli per sentence otherwise."""
    detected = "pt"                  # the language of the last transcription (whisper's detection)

    def __init__(self, cfg):
        self.cfg = cfg
        self.model = self._find_model()
        self.server = None
        self.port = int(cfg["whisper_port"])
        self.lock = threading.Lock()
        self.cli = shutil.which("whisper-cli")
        self.server_bin = shutil.which("whisper-server")

    def _find_model(self) -> str:
        if self.cfg["whisper_model"]:
            return str(Path(self.cfg["whisper_model"]).expanduser())
        for pat in self.cfg["whisper_model_search"]:
            hits = sorted(glob.glob(str(Path(pat).expanduser())))
            if hits:
                return hits[0]
        return ""

    @property
    def available(self) -> bool:
        return bool(self.model) and bool(self.server_bin or self.cli)

    def start(self):
        if not self.server_bin or not self.model:
            return
        cmd = [self.server_bin, "-m", self.model, "-l", "pt", "--host", "127.0.0.1", "--port", str(self.port),
               "-t", str(self.cfg["whisper_threads"]), "--no-timestamps", "--convert"]
        self.server = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                       stderr=subprocess.DEVNULL)
        for _ in range(600):
            if self.server.poll() is not None:
                log("whisper-server exited early; falling back to whisper-cli")
                self.server = None
                return
            try:
                with socket.create_connection(("127.0.0.1", self.port), timeout=0.2):
                    log(f"whisper-server ready ({Path(self.model).name})")
                    return
            except OSError:
                time.sleep(0.1)
        log("whisper-server did not come up; falling back to whisper-cli")
        self.server.kill()
        self.server = None

    def stop(self):
        if self.server and self.server.poll() is None:
            self.server.terminate()
            try:
                self.server.wait(5)
            except subprocess.TimeoutExpired:
                self.server.kill()

    def transcribe(self, pcm: bytes, lang: str = "pt", prompt: str | None = None, timeout: float = 60,
                   suppress_nst: bool = False) -> str:
        """The words in `lang` (a whisper code, or "auto"); the language whisper heard goes to
        self.detected (a code; only the server reports it, the CLI leaves the asked one). suppress_nst: no
        non-speech tokens (what the daemon uses)."""
        if not self.available:
            return ""
        self.detected = lang
        with self.lock:
            try:
                p = self.cfg["whisper_prompt"] if prompt is None else prompt
                if self.server and self.server.poll() is None:
                    return self._server(pcm, lang, p, timeout, suppress_nst)
                return self._cli(pcm, lang, p, timeout, suppress_nst)
            except Exception as e:  # noqa: BLE001
                log("whisper failed:", e)
                return ""

    def _server(self, pcm: bytes, lang: str, prompt: str, timeout: float, suppress_nst: bool) -> str:
        import urllib.request
        boundary = "----barchvoice"
        fields = {"temperature": "0.0", "response_format": "verbose_json", "language": lang, "prompt": prompt}
        if suppress_nst:
            fields["suppress_nst"] = "true"
        body = b""
        for k, v in fields.items():
            body += f"--{boundary}\r\nContent-Disposition: form-data; name=\"{k}\"\r\n\r\n{v}\r\n".encode()
        body += (f"--{boundary}\r\nContent-Disposition: form-data; name=\"file\"; filename=\"a.wav\"\r\n"
                 f"Content-Type: audio/wav\r\n\r\n").encode() + wav_bytes(pcm) + f"\r\n--{boundary}--\r\n".encode()
        req = urllib.request.Request(f"http://127.0.0.1:{self.port}/inference", data=body, method="POST",
                                     headers={"Content-Type": f"multipart/form-data; boundary={boundary}"})
        with urllib.request.urlopen(req, timeout=timeout) as r:
            data = json.loads(r.read().decode())
        name = str(data.get("detected_language") or "").lower()
        self.detected = LANG_BY_NAME.get(name, lang)
        return (data.get("text") or "").strip()

    def _cli(self, pcm: bytes, lang: str, prompt: str, timeout: float, suppress_nst: bool) -> str:
        path = RUNTIME / "barch-voice-in.wav"
        path.write_bytes(wav_bytes(pcm))
        r = run([self.cli, "-m", self.model, "-l", lang, "-t", str(self.cfg["whisper_threads"]), "-nt", "-np",
                 *(["--prompt", prompt] if prompt else []), *(["-sns"] if suppress_nst else []), "-f", str(path)], timeout=max(120, timeout * 2))
        return " ".join(line.strip() for line in r.stdout.splitlines() if line.strip())


# ---------------------------------------------------------------- text to speech

class Speaker:
    def __init__(self, cfg, on_busy):
        self.cfg = cfg
        self.on_busy = on_busy          # called with True while sound plays (the mic ignores it)
        self.piper = shutil.which("piper") or shutil.which("piper-tts")
        self.warned = False
        self.player = shutil.which("pw-play") or shutil.which("paplay")
        self.dir = Path(cfg["tts_dir"]).expanduser()
        self.lock = threading.Lock()
        self.current = None
        self.chimes = {}
        self._make_chimes()

    @property
    def available(self) -> bool:
        return bool(self.piper and self.player and self.voice_model())

    def voice_for(self, lang: str) -> str:
        """The Piper voice of a language: tts_voice for Portuguese, tts_voices[lang] or languages.json."""
        if lang == "pt":
            return self.cfg["tts_voice"]
        return (self.cfg.get("tts_voices") or {}).get(lang) or (LANGUAGES.get(lang) or {}).get("voice") or ""

    def has(self, lang: str) -> bool:
        return bool(self.piper and self.player and self.voice_model(self.voice_for(lang)))

    def download(self, voice: str) -> bool:
        """The voice's model, with the downloader the AUR piper-tts ships."""
        self.dir.mkdir(parents=True, exist_ok=True)
        try:
            # the AUR package calls the module piper_tts since 1.9, piper before
            mod = "piper_tts" if importlib.util.find_spec("piper_tts") else "piper"
            r = subprocess.run([sys.executable, "-m", f"{mod}.download_voices", "--download-dir", str(self.dir), voice],
                               capture_output=True, text=True, timeout=600)
        except (OSError, subprocess.TimeoutExpired) as e:
            log("voice download failed:", voice, e)
            return False
        ok = bool(self.voice_model(voice))
        log(f"voice {voice}:", "downloaded" if ok else "download failed " + (r.stderr or "").strip()[-200:])
        return ok

    def voice_model(self, v: str = "") -> str:
        """The .onnx of a voice (tts_voice by default) under tts_dir (also one level down, how older piper laid them out)."""
        v = v or self.cfg["tts_voice"]
        if not v:
            return ""
        for pat in (f"{v}.onnx", f"*/{v}.onnx"):
            hits = sorted(self.dir.glob(pat))
            if hits:
                return str(hits[0])
        return ""

    def _tone(self, parts, name):
        """parts: [(freq, ms)] → short wav in the runtime dir."""
        rate = 48000
        frames = bytearray()
        for freq, ms in parts:
            n = int(rate * ms / 1000)
            for i in range(n):
                env = min(1.0, i / (rate * 0.008), (n - i) / (rate * 0.03))
                v = int(9000 * env * math.sin(2 * math.pi * freq * i / rate))
                frames += struct.pack("<h", v)
        path = RUNTIME / f"barch-voice-{name}.wav"
        with wave.open(str(path), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(rate)
            w.writeframes(bytes(frames))
        self.chimes[name] = path

    def _make_chimes(self):
        try:
            self._tone([(880, 70), (1320, 110)], "wake")      # "I'm listening"
            self._tone([(1320, 60)], "ok")                     # done
            self._tone([(440, 90), (330, 140)], "fail")        # no
        except OSError as e:
            log("could not write the chimes:", e)

    def chime(self, name):
        p = self.chimes.get(name)
        if p and self.player:
            self._play(p)

    def _play(self, path: Path):
        with self.lock:
            self.on_busy(True)
            try:
                self.current = subprocess.Popen([self.player, "-P", '{ application.name = "barch-voice" }', str(path)],
                                                stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                                stderr=subprocess.DEVNULL)
                self.current.wait(60)
            except Exception as e:  # noqa: BLE001
                log("playback failed:", e)
            finally:
                self.current = None
                time.sleep(0.25)        # the room's echo of our own voice
                self.on_busy(False)

    def say(self, text: str, lang: str = "pt") -> bool:
        text = (text or "").strip()
        if not text:
            return False
        model = self.voice_model(self.voice_for(lang))
        if lang != "pt" and not model:
            log(f"say (no voice for {lang}):", text)
            return False
        if not self.available:
            log("say (no piper):", text)
            if not self.warned:
                self.warned = True
                why = "piper-tts not installed" if not self.piper else f"voice {self.cfg['tts_voice']} not in {self.dir}"
                log(f"spoken answers off: {why} (barch voice setup --install)")
            return False
        out = RUNTIME / "barch-voice-say.wav"
        try:
            r = subprocess.run([self.piper, "-m", model or self.voice_model(), "--length-scale", str(1 / float(self.cfg["tts_speed"])),
                                "-f", str(out)], input=text, capture_output=True, text=True, timeout=60)
            if r.returncode != 0:
                log("piper failed:", r.stderr.strip()[-300:])
                return False
        except Exception as e:  # noqa: BLE001
            log("piper failed:", e)
            return False
        self._play(out)
        return True

    def hush(self):
        p = self.current
        if p and p.poll() is None:
            p.terminate()


# ---------------------------------------------------------------- the desktop

class Desktop:
    """What the intents resolve against: apps, projects, palettes, scenes, VPN regions."""

    def __init__(self, cfg):
        self.cfg = cfg
        self.apps: dict[str, str] = {}          # normalized name → desktop id
        self.app_labels: dict[str, str] = {}    # desktop id → Name
        self.projects: dict[str, str] = {}      # normalized name → path
        self.palettes: dict[str, tuple[str, str]] = {}   # normalized label/id → (id, dark|light)
        self.scenes: dict[str, str] = {}
        self.regions: dict[str, str] = {}       # normalized name → id
        self.region_list: list[dict] = []
        self.loaded = 0

    def refresh(self, force=False):
        if not force and time.time() - self.loaded < 300:
            return
        self.loaded = time.time()
        self._apps()
        self._projects()
        self._bar()

    def _apps(self):
        apps, labels = {}, {}
        dirs = [Path(d) / "applications" for d in
                [os.environ.get("XDG_DATA_HOME", str(HOME / ".local/share"))]
                + os.environ.get("XDG_DATA_DIRS", "/usr/local/share:/usr/share").split(":")]
        seen = set()
        for d in dirs:
            for f in sorted(d.glob("*.desktop")) if d.is_dir() else []:
                if f.name in seen:
                    continue
                seen.add(f.name)
                try:
                    txt = f.read_text(errors="replace")
                except OSError:
                    continue
                entry = txt.split("[Desktop Entry]", 1)[-1].split("\n[", 1)[0]
                kv = dict(line.split("=", 1) for line in entry.splitlines() if "=" in line and not line.startswith("#"))
                if kv.get("NoDisplay", "").lower() == "true" or kv.get("Hidden", "").lower() == "true":
                    continue
                if kv.get("Type", "Application") != "Application":
                    continue
                name = kv.get("Name[pt_BR]") or kv.get("Name[pt]") or kv.get("Name")
                if not name:
                    continue
                labels[f.name] = name
                apps[normalize(name)] = f.name
                for alt in [kv.get("GenericName[pt_BR]"), kv.get("GenericName"), f.stem.split(".")[-1]]:
                    if alt and normalize(alt) not in apps:
                        apps[normalize(alt)] = f.name
        self.apps, self.app_labels = apps, labels

    def _projects(self):
        found = {}
        for root in self.cfg["project_roots"]:
            r = Path(root).expanduser()
            if not r.is_dir():
                continue
            if (r / ".git").exists():
                found[normalize(r.name)] = str(r)
            for child in sorted(r.iterdir()):
                if child.is_dir() and not child.name.startswith("."):
                    found[normalize(child.name)] = str(child)
                    # one more level (Source/<group>/<repo>)
                    if not (child / ".git").exists():
                        for sub in sorted(child.iterdir()):
                            if sub.is_dir() and (sub / ".git").exists():
                                found.setdefault(normalize(sub.name), str(sub))
        self.projects = found

    def _bar(self):
        try:
            r = run([str(BARCH), "--json", "theme", "palettes"], timeout=5)
            d = json.loads(r.stdout) if r.returncode == 0 else {}
            pal = {}
            for side in ("dark", "light"):
                for p in d.get(side, []):
                    pal[normalize(p["label"])] = (p["id"], side)
                    pal.setdefault(normalize(p["id"]), (p["id"], side))
            if pal:
                self.palettes = pal
        except Exception:  # noqa: BLE001
            pass
        try:
            r = run([str(BARCH), "--json", "wallpaper", "list"], timeout=5)
            d = json.loads(r.stdout) if r.returncode == 0 else {}
            sc = {}
            for s in d.get("scenes", []):
                sc[normalize(s["label"])] = s["id"]
                sc.setdefault(normalize(s["id"]), s["id"])
            if sc:
                self.scenes = sc
        except Exception:  # noqa: BLE001
            pass
        try:
            r = run([str(BARCH), "--json", "vpn", "regions"], timeout=8)
            d = json.loads(r.stdout) if r.returncode == 0 else {}
            rg = {}
            for x in d.get("regions", []):
                rg[normalize(x.get("name", ""))] = x["id"]
            if rg:
                self.regions = rg
                self.region_list = d["regions"]
        except Exception:  # noqa: BLE001
            pass

    def region_for(self, text: str) -> str | None:
        """A PIA region from a spoken place: 'alemanha' → the plain German region, else by name."""
        q = normalize(text)
        if not q or q in ("auto", "automatica", "automatico", "mais rapida", "melhor"):
            return "auto"
        cc = COUNTRIES.get(q) or (COUNTRIES.get(q[:-1]) if q.endswith("s") else None)
        if cc:
            plain = [r for r in self.region_list if r.get("country") == cc and "streaming" not in r["name"].lower()]
            any_ = [r for r in self.region_list if r.get("country") == cc]
            if plain or any_:
                return (plain or any_)[0]["id"]
        names = {k: v for k, v in self.regions.items() if "streaming" not in k}
        return fuzzy(q, names, cutoff=0.75)

    def default_browser(self) -> str:
        try:
            r = run(["xdg-settings", "get", "default-web-browser"], timeout=5)
            return r.stdout.strip()
        except Exception:  # noqa: BLE001
            return ""

    def clients(self) -> list[dict]:
        try:
            r = run(["hyprctl", "-j", "clients"], timeout=3)
            return json.loads(r.stdout) if r.stdout.strip() else []
        except Exception:  # noqa: BLE001
            return []

    def active_window(self) -> dict:
        try:
            r = run(["hyprctl", "-j", "activewindow"], timeout=3)
            return json.loads(r.stdout) if r.stdout.strip() else {}
        except Exception:  # noqa: BLE001
            return {}

    def locked(self) -> bool:
        try:
            r = run(["qs", "-p", str(HOME / ".config/quickshell/lock"), "ipc", "call", "lock", "state"], timeout=3)
            return bool(json.loads(r.stdout).get("locked"))
        except Exception:  # noqa: BLE001
            return False


# ---------------------------------------------------------------- intents

class Intents:
    def __init__(self, cfg, desktop: Desktop, speaker: Speaker, ask_claude):
        self.cfg = cfg
        self.desktop = desktop
        self.speaker = speaker
        self.ask_claude = ask_claude
        self.rules = []
        self.aliases = {}
        self.pending = None          # (expires, callable, what, id) waiting for the confirmation window
        self.dry = False             # `voice.py match`: say what would run, run nothing
        # short memory: the last command (for "mais", "de novo"), the window we opened or touched
        # last (for "ele", "essa janela") and the last exchanges (for the Claude fallback)
        self.last = None             # (rule, groups, res, time)
        self.window = ""             # hyprland address of "ele"
        self.launch_until = 0.0      # while > now, an app was just opened and its window may still be coming
        self.history = []            # [(heard, said)] newest last, at most 6
        self.load()

    def load(self):
        data = json.loads((HERE / "commands.json").read_text())
        self.aliases = {normalize(k): v for k, v in data.get("app_aliases", {}).items()}
        rules = []
        for r in data["intents"]:
            pats = [re.compile("^(?:" + p + ")$") for p in r["patterns"]]
            rules.append((r, pats))
        self.rules = rules
        log(f"{len(rules)} intents loaded")

    # -- helpers for templates
    def _expand(self, s: str, groups: dict) -> str:
        def sub(m):
            k = m.group(1)
            return str(groups.get(k, ""))
        return re.sub(r"(?<!\{)\{(\w+)\}(?!\})", sub, s)

    def _onoff(self, groups: dict) -> str:
        v = groups.get("verb", "")
        return "off" if re.search(r"^off$|desl|desat|desconect|derrub|tira|fecha|cancela|remove|apaga|^para|^sai|^desce", v) else "on"

    def handle(self, text: str, heard=True) -> dict:
        """Returns {"matched": bool, "say": str, "intent": name}."""
        raw = fix_names(re.sub(r"^(?:barch|bart|bartch)\b[ ,]*", "", normalize(text)).strip())
        t = strip_fillers(raw)
        if not t:
            return {"matched": False, "say": ""}
        long = len(t.split()) > 14           # a paragraph is not a table command, whatever word it starts with
        self.desktop.refresh()

        # a yes/no for a pending confirmation
        if self.pending:
            expires, fn = self.pending[:2]
            self.pending = None
            if time.time() < expires:
                if re.fullmatch(r"(sim|confirma|confirmo|pode|isso|vai|bora|yes|ok|okay|claro)( .*)?", t):
                    return fn()
                if re.fullmatch(r"(nao|cancela|cancelar|deixa|esquece|para|no)( .*)?", t):
                    return {"matched": True, "say": "Cancelado.", "intent": "cancel"}

        # "coloca ele no workspace dois" → "coloca a janela no workspace dois", on the window we remember
        referring = bool(PRONOUNS.search(t)) and len(t.split()) > 1 and bool(self.window or self.launch_until > time.time() or self.dry)
        if referring:
            raw = normalize(PRONOUNS.sub("a janela", raw)).replace("a a janela", "a janela").replace("o a janela", "a janela")
            t = normalize(PRONOUNS.sub("a janela", t)).replace("a a janela", "a janela").replace("o a janela", "a janela")

        for rule, pats in self.rules:
            if long and rule.get("kind") != "remind":
                continue
            for p in pats:
                m = p.match(raw) or (p.match(t) if t != raw else None)
                if m:
                    groups = {k: (v or "") for k, v in m.groupdict().items()}
                    if referring and rule["name"] in WINDOW_INTENTS and not self.dry:
                        self.focus_remembered()
                    try:
                        res = self.execute(rule, groups, t)
                    except Exception as e:  # noqa: BLE001
                        log("intent failed:", rule["name"], e)
                        res = {"matched": True, "say": "Deu erro: " + str(e)[:80], "intent": rule["name"], "ok": False}
                    if res is not None:
                        res.setdefault("intent", rule["name"])
                        if rule.get("kind") != "again":
                            self.remember(rule, groups, res)
                        return res
        return {"matched": False, "say": ""}

    # -- short memory
    def remember(self, rule: dict, groups: dict, res: dict):
        """After a command ran: it is what "mais"/"de novo" repeat, its window is "ele"."""
        now = time.time()
        if self.last and self.last[0] is rule and now - self.last[3] < float(self.cfg["context_s"]) \
                and res.get("ok", True) and res.get("say") and res.get("say") == self.last[2].get("say"):
            res["say"] = ""          # the same answer twice in a row: a chime is enough
            res.setdefault("sound", "default")
        self.last = (rule, dict(groups), dict(res), now)
        if rule["name"] in WINDOW_INTENTS and rule["name"] != "window-close" and not self.dry:
            win = self.desktop.active_window()
            if win.get("address"):
                self.window = win["address"]

    def note(self, heard: str, said: str):
        self.history = (self.history + [(heard, said)])[-6:]

    def watch_launch(self):
        """An app was just started: the first new window is "ele" (polled, in the background)."""
        before = {c.get("address") for c in self.desktop.clients()}
        self.launch_until = time.time() + float(self.cfg["launch_wait_s"])

        def poll():
            while time.time() < self.launch_until:
                time.sleep(0.4)
                for c in self.desktop.clients():
                    if c.get("address") not in before and c.get("mapped", True):
                        self.window = c["address"]
                        self.launch_until = 0
                        return
        threading.Thread(target=poll, daemon=True).start()

    def focus_remembered(self) -> bool:
        """Bring "ele" to the front (waiting a little if it is still opening). False when it is gone."""
        deadline = time.time() + 4
        while not self.window and self.launch_until > time.time() and time.time() < deadline:
            time.sleep(0.2)
        if not self.window:
            return False
        clients = {c.get("address"): c for c in self.desktop.clients()}
        if self.window not in clients:
            self.window = ""
            return False
        if self.desktop.active_window().get("address") != self.window:
            run(["hyprctl", "dispatch", f"hl.dsp.focus({{ window = 'address:{self.window}' }})"], timeout=5)
            time.sleep(0.15)
        return True

    def find_window(self, name: str) -> dict | None:
        """A window by what it is called: the app's name or alias, its class, or a word of its title."""
        q = normalize(name)
        if not q:
            return None
        alias = self._alias(q)
        if alias and alias.endswith(".desktop"):
            q = normalize(alias[:-8].split(".")[-1].replace("-launcher", ""))
        elif alias == "foot" or q in ("terminal", "console"):
            q = "foot"
        elif alias == "browser":
            did = self.desktop.default_browser() or ""
            q = normalize(did[:-8]) if did.endswith(".desktop") else q
        clients = [c for c in self.desktop.clients() if c.get("address")]
        classes = {}
        for c in clients:
            for key in (c.get("class"), c.get("initialClass")):
                if key:
                    classes.setdefault(normalize(key), c)
        hit = fuzzy(q, classes, cutoff=0.75)
        if hit:
            return hit
        if len(q) >= 4:
            for c in clients:
                if q in normalize(c.get("title", "")) or q in normalize(c.get("initialTitle", "")):
                    return c
        return None

    def confirm(self, what: str, fn) -> dict:
        """Nothing runs until the window in the bar (or a "sim" said with Super+B) says so."""
        self.pending = (time.time() + float(self.cfg["confirm_s"]), fn, what, time.time_ns() // 1000)
        return {"matched": True, "say": "", "intent": "confirm", "sound": None}

    def close(self, win: dict) -> dict:
        """Ask, then close that window and no other: the focus may have moved while the question was up."""
        addr = win.get("address", "")
        if not addr:
            return {"matched": True, "say": "Não tem janela em foco.", "ok": False}
        name = " · ".join(x for x in (win.get("class", ""), (win.get("title") or "")[:60]) if x)

        def go():
            run(["hyprctl", "dispatch", f"hl.dsp.focus({{ window = 'address:{addr}' }})"], timeout=5)
            time.sleep(0.15)
            ok = self.desktop.active_window().get("address") == addr
            if ok:
                run(["hyprctl", "dispatch", "hl.dsp.window.close()"], timeout=5)
            return {"matched": True, "say": "" if ok else "A janela já não está aberta.", "ok": ok, "intent": "confirmed", "sound": None}
        return self.confirm(f"Vou fechar esta janela: {name}", go)

    def answer_pending(self, text: str, lang: str) -> dict | None:
        """Outside Portuguese only the yes/no to a pending confirmation is handled here."""
        if not self.pending:
            return None
        expires, fn = self.pending[:2]
        self.pending = None
        if time.time() >= expires:
            return None
        answer = yes_no(re.sub(r"^\W*(?:barch|bart|bartch|bartsch)\b[ ,]*", "", text, flags=re.I))
        if answer is True:
            return fn()
        if answer is False:
            return {"matched": True, "say": msg(lang, "cancel"), "intent": "cancel"}
        return None

    def execute(self, rule: dict, g: dict, text: str) -> dict | None:
        kind = rule.get("kind", "exec")
        say = rule.get("say", "")
        res = {"matched": True, "say": "", "ok": True}
        for k, v in rule.get("defaults", {}).items():
            if not g.get(k):
                g[k] = v
        for k, table in rule.get("map", {}).items():
            if k in g:
                g[k] = table.get(normalize(g[k]), g[k])
        if "onoff" in rule:
            g["onoff"] = rule["onoff"] if rule["onoff"] in ("on", "off") else self._onoff(g)
            g["onoff_pt"] = "ligado" if g["onoff"] == "on" else "desligado"
        if "sound" in rule:
            res["sound"] = rule["sound"]
        for k in list(g):
            if k.startswith("n_") and g[k]:
                n = number_from(g[k])
                if n is None:
                    return None
                g[k] = str(n)
        if self.dry:
            return self._plan(kind, rule, g, res)

        if kind == "exec":
            cmd = [self._expand(a, g) for a in rule["run"]]
            r = run(cmd, timeout=rule.get("timeout", 30))
            res["ok"] = r.returncode == 0
            if not res["ok"]:
                err = (r.stderr or r.stdout).strip().splitlines()
                res["say"] = rule.get("fail", "Não consegui. " + (err[-1][:80] if err else ""))
                return res
            if rule.get("say_output"):
                res["say"] = r.stdout.strip()[:400]
                return res
        elif kind == "spawn":
            spawn([self._expand(a, g) for a in rule["run"]])
        elif kind == "hypr":
            r = run(["hyprctl", "dispatch", self._expand(rule["dispatch"], g)], timeout=5)
            res["ok"] = r.returncode == 0 and "ok" in r.stdout.lower()
        elif kind == "app":
            return self._app(g.get("app", ""), res)
        elif kind == "close":
            return self.close(self.desktop.active_window())
        elif kind == "again":
            return self._again(rule.get("how", "again"), text)
        elif kind == "winref":
            win = self.find_window(g.get("win", ""))
            if not win:
                return None                      # "fecha o fulano" with no such window: maybe something else
            if rule.get("action") == "close":
                return self.close(win)
            else:
                run(["hyprctl", "dispatch", f"hl.dsp.focus({{ window = 'address:{win['address']}' }})"], timeout=5)
                self.window = win["address"]
                res["sound"] = None
            res["window"] = win.get("title", "")
        elif kind == "project":
            return self._project(g.get("proj", ""), rule.get("with", ""), res)
        elif kind == "palette":
            hit = fuzzy(g.get("palette", ""), self.desktop.palettes)
            if not hit:
                res["say"] = "Não conheço essa paleta."
                res["ok"] = False
                return res
            pid, side = hit
            r = run([str(BARCH), "theme", side, pid], timeout=20)
            res["ok"] = r.returncode == 0
            say = rule.get("say", "").replace("{palette}", pid)
        elif kind == "scene":
            hit = fuzzy(g.get("scene", ""), self.desktop.scenes)
            if not hit:
                res["say"] = "Não conheço esse papel de parede."
                res["ok"] = False
                return res
            extra = ["--lock"] if "bloqueio" in text or "lock" in text else ["--desktop"] if "desktop" in text or "area de trabalho" in text else []
            r = run([str(BARCH), "wallpaper", hit] + extra, timeout=20)
            res["ok"] = r.returncode == 0
        elif kind == "region":
            hit = self.desktop.region_for(g.get("region", ""))
            if not hit:
                res["say"] = "Não achei essa região."
                res["ok"] = False
                return res
            r = run([str(BARCH), rule.get("what") or "vpn", "on", hit], timeout=90)
            res["ok"] = r.returncode == 0
            say = rule.get("say", "").replace("{region}", g.get("region") or "automática")
        elif kind == "confirm":
            cmd = [self._expand(a, g) for a in rule["run"]]
            return self.confirm(rule.get("ask", "Tem certeza?"), lambda: self._confirmed(cmd, rule.get("say", "")))
        elif kind == "say":
            pass
        elif kind == "time":
            now = datetime.now()
            say = f"São {now.hour} e {now.minute:02d}." if now.minute else f"São {now.hour} horas em ponto."
        elif kind == "date":
            now = datetime.now()
            dias = ["segunda-feira", "terça-feira", "quarta-feira", "quinta-feira", "sexta-feira", "sábado", "domingo"]
            meses = ["janeiro", "fevereiro", "março", "abril", "maio", "junho", "julho", "agosto", "setembro",
                     "outubro", "novembro", "dezembro"]
            say = f"Hoje é {dias[now.weekday()]}, {now.day} de {meses[now.month - 1]}."
        elif kind == "health":
            r = run([str(BARCH), "--json", "health"], timeout=30)
            try:
                d = json.loads(r.stdout)
                issues = d.get("issues") or d.get("items") or []
                if isinstance(issues, dict):
                    issues = [v for v in issues.values() if v]
                say = "Tudo em ordem." if not issues else f"{len(issues)} pontos de atenção: " + "; ".join(
                    (i.get("title") or i.get("text") or str(i)) if isinstance(i, dict) else str(i) for i in issues[:4])
            except Exception:  # noqa: BLE001
                say = r.stdout.strip()[:300] or "Não consegui ler a saúde do sistema."
        elif kind == "remind":
            mins = number_from(g.get("n_min", "")) or 0
            what = g.get("what", "").strip() or "lembrete"
            if mins <= 0:
                return None
            r = run(["systemd-run", "--user", "--quiet", "--collect", f"--on-active={mins}min",
                     str(BARCH), "notify", "Lembrete", what, "--critical"], timeout=10)
            res["ok"] = r.returncode == 0
            say = f"Te lembro em {mins} minuto{'s' if mins != 1 else ''}."
        elif kind == "claude":
            return self.ask_claude(g.get("q") or text)  # pragma: no cover (dry mode returned above)
        elif kind == "hush":
            self.speaker.hush()
            res["sound"] = None
            return res
        else:
            return None
        res["say"] = self._expand(say, g)
        return res

    def _plan(self, kind, rule, g, res):
        """What execute would do, for `voice.py match` (nothing runs)."""
        plan = {"matched": True, "intent": rule["name"], "kind": kind, "say": self._expand(rule.get("say", ""), g),
                "groups": {k: v for k, v in g.items() if v}}
        if kind in ("exec", "spawn", "confirm"):
            plan["run"] = [self._expand(a, g) for a in rule["run"]]
        elif kind == "hypr":
            plan["dispatch"] = self._expand(rule["dispatch"], g)
        elif kind == "app":
            q = normalize(g.get("app", ""))
            plan["app"] = self._alias(q) or fuzzy(q, self.desktop.apps, cutoff=0.7) or "(not found → Claude)"
        elif kind == "project":
            if rule.get("with") == "claude" and self.more_than_a_project(g.get("proj", "")):
                return None
            plan["project"] = fuzzy(g.get("proj", ""), self.desktop.projects, cutoff=0.6) or "(not found)"
            plan["with"] = rule.get("with", "")
        elif kind == "again":
            plan["how"] = rule.get("how", "again")
            plan["repeats"] = self.last[0]["name"] if self.last else "(nothing recent: ignored)"
        elif kind == "winref":
            win = self.find_window(g.get("win", ""))
            plan["action"] = rule.get("action", "focus")
            plan["window"] = f"{win.get('class')}: {win.get('title')}" if win else "(no such window → next rule)"
        elif kind == "palette":
            plan["palette"] = fuzzy(g.get("palette", ""), self.desktop.palettes) or "(not found)"
        elif kind == "scene":
            plan["scene"] = fuzzy(g.get("scene", ""), self.desktop.scenes) or "(not found)"
        elif kind == "region":
            plan["region"] = self.desktop.region_for(g.get("region", "")) or "(not found)"
            plan["what"] = rule.get("what") or "vpn"
        return plan

    def _again(self, how: str, text: str) -> dict | None:
        """"mais" / "menos" / "de novo": the last command again, a step further, or its inverse."""
        if not self.last or time.time() - self.last[3] > float(self.cfg["context_s"]):
            return None
        rule, groups, _, _ = self.last
        groups = dict(groups)
        adj = rule.get("adjust")
        if adj and how in ("more", "less"):
            cur = number_from(groups.get(adj["group"], "")) or 0
            groups[adj["group"]] = str(max(0, cur + (adj["by"] if how == "more" else -adj["by"])))
        elif how in ("more", "less") and rule.get("direction"):
            # "menos" after "menos" keeps going down: the pair knows which side is which
            if rule["direction"] != how:
                rule = next((r for r, _ in self.rules if r["name"] == rule.get("inverse")), None)
                if not rule:
                    return None
        elif how == "less":
            return None
        if self.dry:
            plan = self.execute(rule, groups, text) or {}
            plan["via"] = how
            return plan
        res = self.execute(rule, groups, text)
        if res is not None:
            res.setdefault("intent", rule["name"])
            self.remember(rule, groups, res)
        return res

    def _confirmed(self, cmd, say):
        r = run(cmd, timeout=30)
        return {"matched": True, "say": say if r.returncode == 0 else "Não deu.", "ok": r.returncode == 0,
                "intent": "confirmed"}

    def _alias(self, q: str) -> str | None:
        """An alias said exactly, or inside what was said ("painel de controle do hyprland")."""
        more = " e " in q or len(q.split()) > 5              # there is something else to do in the sentence
        return self.aliases.get(q) or (fuzzy(q, self.aliases, cutoff=0.85) if len(q) >= 4 and not more else None)

    def _app(self, name: str, res: dict) -> dict | None:
        q = normalize(name)
        if not q:
            return None
        alias = self._alias(q)
        if alias:
            if alias == "browser":
                did = self.desktop.default_browser()
                if did:
                    self.watch_launch()
                    spawn(["uwsm", "app", "--", did])
                    return res
            elif alias.endswith(".desktop"):
                self.watch_launch()
                spawn(["uwsm", "app", "--", alias])
                return res
            else:
                self.watch_launch()
                spawn(["uwsm", "app", "--", *alias.split()])
                return res
        # "roda os testes do fragmenta", "abre o spotify e aumenta o volume": more than the name of an app
        did = self.desktop.apps.get(q) or (None if len(q.split()) > 4 or " e " in q else fuzzy(q, self.desktop.apps, cutoff=0.7))
        if not did:
            # not an app we know: let the sentence go on to the Claude fallback instead of a dead end
            log("no app for:", q)
            return None
        self.watch_launch()
        spawn(["uwsm", "app", "--", did])
        res["app"] = self.desktop.app_labels.get(did, did)
        return res

    def more_than_a_project(self, said: str) -> bool:
        """"fragmenta e arruma o login": there is work after the name, so it is for an agent, not a bare terminal."""
        q = normalize(said)
        return q not in self.desktop.projects and len(q.split()) > 3

    def _project(self, name: str, with_: str, res: dict) -> dict | None:
        if with_ == "claude" and self.more_than_a_project(name):
            return None
        path = fuzzy(name, self.desktop.projects, cutoff=0.6)
        if not path:
            res["ok"] = False
            res["say"] = f"Não achei o projeto {name}."
            return res
        term = self.cfg["terminal"]
        title = Path(path).name
        self.watch_launch()
        if with_ == "claude":
            spawn(["uwsm", "app", "--", term, "-D", path, "-T", f"Claude: {title}", "claude"])
        elif with_ == "nvim":
            spawn(["uwsm", "app", "--", term, "-D", path, "-T", title, "-e", "nvim", "."])
        elif with_ == "files":
            spawn(["uwsm", "app", "--", "xdg-open", path])
        else:
            spawn(["uwsm", "app", "--", term, "-D", path, "-T", title])
        res["project"] = title
        return res


# ---------------------------------------------------------------- the daemon

class Voice:
    def __init__(self):
        self.cfg = dict(DEFAULTS)
        try:
            self.cfg.update(json.loads((HERE / "config.json").read_text()))
        except (OSError, json.JSONDecodeError) as e:
            log("config.json not used:", e)
        if os.environ.get("BARCH_VOICE_DEBUG") == "1":
            self.cfg["debug"] = True
        for k in ("XDG_RUNTIME_DIR",):
            os.environ.setdefault(k, str(RUNTIME))
        STATE_DIR.mkdir(parents=True, exist_ok=True)
        self.state = {"state": "starting", "heard": "", "said": "", "time": time.time(), "confirm": None,
                      "whisper": False, "tts": False, "model": ""}
        self.language = self._load_language()   # what whisper listens in: a code of languages.json, or "auto"
        self.downloading = ""                    # the Piper voice being downloaded for it
        self.statelock = threading.Lock()
        self.playing_until = 0.0
        self.stop_event = threading.Event()
        self.whisper = Whisper(self.cfg)
        self.speaker = Speaker(self.cfg, self._busy)
        self.desktop = Desktop(self.cfg)
        self.intents = Intents(self.cfg, self.desktop, self.speaker, self.ask_claude)
        self.capture = None
        self.worklock = threading.Lock()  # whisper
        self.cmdlock = threading.Lock()   # one command at a time; a dictation never waits for it (Claude can take a minute)
        # a recording (dictation or command): the capture loop fills dict_buf while dictating; dict_stop asks it to end there
        self.dict_language = self._load_dict_language()
        self.dictating = False
        self.rec_mode = "dictation"     # what the recording is for: "dictation" or "command"
        self.dict_buf: list[bytes] = []
        self.dict_stop = ""             # "", "stop" (transcribe what there is) or "cancel"
        self.dict_lock = threading.Lock()
        self.write_state("starting")

    # -- language
    def _load_language(self) -> str:
        try:
            code = LANG_FILE.read_text().strip()
        except OSError:
            code = str(self.cfg.get("language") or "pt")
        return code if code in LANGUAGES else "pt"

    def set_language(self, code: str) -> dict:
        code = (code or "").strip().lower()
        if code not in LANGUAGES:
            return {"ok": False, "error": f"unknown language {code!r} (voice.py languages lists them)"}
        self.language = code
        atomic_write(LANG_FILE, code + "\n")
        log("language:", code)
        self.ensure_voice(code)
        self.write_state()
        return {"ok": True, **self.language_info()}

    def _load_dict_language(self) -> str:
        try:
            code = DICT_LANG_FILE.read_text().strip()
        except OSError:
            code = "follow"
        return code if code == "follow" or code in LANGUAGES else "follow"

    def set_dictation_language(self, code: str) -> dict:
        code = (code or "").strip().lower()
        if code in ("same", "voice", "default"):
            code = "follow"
        if code != "follow" and code not in LANGUAGES:
            return {"ok": False, "error": f"unknown language {code!r} (voice.py languages lists them; follow = the voice language)"}
        self.dict_language = code
        atomic_write(DICT_LANG_FILE, code + "\n")
        log("dictation language:", code)
        self.write_state()
        return {"ok": True, **self.language_info()}

    def dictation_lang(self) -> str:
        """What whisper transcribes the dictation in: a code, or "auto"."""
        return self.language if self.dict_language == "follow" else self.dict_language

    def ensure_voice(self, code: str):
        """Download the Piper voice of a language in the background the first time it is picked."""
        # auto: the two he speaks; any other detected language speaks if its voice is there
        for c in (["pt", "en"] if code == "auto" else [code]):
            v = self.speaker.voice_for(c)
            if v and self.speaker.piper and not self.speaker.voice_model(v) and not self.downloading:
                def work(v=v):
                    self.downloading = v
                    self.write_state()
                    try:
                        self.speaker.download(v)
                    finally:
                        self.downloading = ""
                        self.write_state()
                threading.Thread(target=work, daemon=True).start()
                return

    def language_info(self) -> dict:
        e = LANGUAGES.get(self.language, {})
        voice = self.speaker.voice_for(self.language) if self.language != "auto" else ""
        d = self.dictation_lang()
        de = LANGUAGES.get(d, {})
        return {"language": self.language, "language_name": e.get("name", self.language),
                "language_native": e.get("native", ""), "voice": voice,
                "dictation_language": self.dict_language, "dictation_effective": d,
                "dictation_language_name": "Automatic" if d == "auto" else de.get("name", d),
                "voice_ready": self.speaker.has(self.language) if self.language != "auto" else self.speaker.available,
                "downloading": self.downloading}

    # -- state for the bar
    def write_state(self, state=None, **kw):
        with self.statelock:           # the voice download thread writes it too (same .tmp file)
            self._write_state(state, **kw)

    def _write_state(self, state=None, **kw):
        if state and (not self.dictating or state in ("dictating", "hearing")):
            self.state["state"] = state          # a command that ends during a dictation leaves its red microphone alone
        self.state.update(kw)
        self.state["time"] = time.time()
        p = self.intents.pending if getattr(self, "intents", None) else None
        self.state["confirm"] = {"id": p[3], "text": p[2]} if p and time.time() < p[0] else None
        self.state["whisper"] = self.whisper.available
        self.state["tts"] = self.speaker.available
        self.state["model"] = Path(self.whisper.model).name if self.whisper.model else ""
        self.state.update(self.language_info())
        try:
            atomic_write(STATE_FILE, json.dumps(self.state))
        except OSError as e:
            log("state:", e)

    def _busy(self, on: bool):
        self.playing_until = float("inf") if on else time.time() + 0.3

    # -- audio
    def _capture_cmd(self):
        # no media.role: "Communication" makes WirePlumber route the stream to another source (the
        # onboard line-in here), not the default microphone. --raw: no WAV header on the pipe.
        cmd = ["pw-record", "-P", '{ application.name = "barch-voice" node.name = "barch-voice" }',
               "--rate", str(RATE), "--channels", "1", "--format", "s16", "--raw"]
        if self.cfg["mic_target"]:
            cmd += ["--target", self.cfg["mic_target"]]
        return cmd + ["-"]

    def listen(self):
        """Capture loop. The microphone stays open so a recording starts at once; outside of one, what it hears is
        dropped unread."""
        start_frames = int(self.cfg["vad_start_frames"])
        mult = float(self.cfg["vad_floor_mult"])
        min_rms = float(self.cfg["vad_min_rms"])
        while not self.stop_event.is_set():
            try:
                self.capture = subprocess.Popen(self._capture_cmd(), stdout=subprocess.PIPE, stdin=subprocess.DEVNULL,
                                                stderr=subprocess.PIPE, bufsize=0)
            except OSError as e:
                log("pw-record:", e)
                self.write_state("error", error=str(e))
                time.sleep(5)
                continue
            if self.state["state"] in ("starting", "error"):
                self.write_state("ready", error="")
            floor = None
            out = self.capture.stdout
            dict_speech = dict_silence = dict_frames = dict_tail = 0
            dict_end = int(self.cfg["dictation_end_ms"] / 20)
            dict_wait = int(float(self.cfg["dictation_wait_s"]) * 50)
            dict_max = {m: int(float(self.cfg[f"{m}_max_s"]) * 50) for m in ("dictation", "command")}
            while not self.stop_event.is_set():
                buf = read_exact(out, BYTES_PER_FRAME)     # pipe reads come in odd sizes
                if buf is None:
                    break
                if self.dictating:
                    if time.time() < self.playing_until:
                        continue                            # the start chime
                    if not dict_frames:
                        dict_speech = dict_silence = dict_tail = 0
                        floor = None
                    dict_frames += 1
                    self.dict_buf.append(buf)
                    x = np.frombuffer(buf, dtype=np.int16).astype(np.float32)
                    rms = float(np.sqrt(np.mean(x * x))) if len(x) else 0.0
                    if floor is None:
                        floor = max(rms, 30.0)
                    elif rms < floor:                       # he may have been talking at the first frame
                        floor = max(30.0, floor * 0.9 + rms * 0.1)
                    if rms > max(floor * mult, min_rms):
                        dict_speech += 1
                        dict_silence = 0
                    else:
                        dict_silence += 1
                    stop, mode = self.dict_stop, self.rec_mode
                    dict_tail = dict_tail + 1 if stop else 0
                    why = dictation_end(stop, dict_tail, dict_speech, dict_silence, dict_frames, start_frames,
                                        dict_end if mode == "dictation" else 0, dict_wait if mode == "dictation" else 0, dict_max[mode])
                    if why:
                        pcm = b"".join(self.dict_buf)
                        if why == "pause" and dict_silence > 15:
                            pcm = pcm[: len(pcm) - (dict_silence - 15) * BYTES_PER_FRAME]   # keep 300 ms of the tail
                        self.dictating, self.dict_buf, self.dict_stop, dict_frames = False, [], "", 0
                        threading.Thread(target=self._command_done if mode == "command" else self._dictation_done,
                                         args=(b"" if why == "cancel" else pcm, why),
                                         daemon=True).start()
                    continue
                dict_frames = 0
            err = b""
            try:
                if self.capture.poll() is None:
                    self.capture.terminate()
                err = self.capture.stderr.read() if self.capture.stderr else b""
            except Exception:  # noqa: BLE001
                pass
            if self.dictating:                 # the microphone went away mid-dictation
                self.dictating, self.dict_buf, self.dict_stop = False, [], ""
                threading.Thread(target=self._dictation_done, args=(b"", "cancel"), daemon=True).start()
            if not self.stop_event.is_set():
                log("capture ended:", err.decode(errors="replace").strip()[-200:])
                self.write_state("error", error="microphone capture ended; retrying")
                time.sleep(3)

    # -- dictation
    def dictate(self, action: str = "toggle", mode: str = "dictation") -> dict:
        """Super+D and Super+B: start recording everything the microphone hears, or end it (stop = transcribe it, then
        type it or do it; cancel = drop it). Either shortcut ends the recording under way, for what it was started.
        The capture loop ends it by itself at its *_max_s."""
        action = action or "toggle"
        if action == "toggle":
            action = "stop" if self.dictating else "start"
        with self.dict_lock:
            if action in ("stop", "cancel"):
                if not self.dictating:
                    return {"ok": False, "error": "not dictating", "dictating": False}
                self.dict_stop = action
                return {"ok": True, "dictating": False, "action": action}
            if action != "start":
                return {"ok": False, "error": f"unknown action {action!r} (start, stop, toggle, cancel)"}
            if self.dictating:
                return {"ok": True, "dictating": True, "action": "start"}
            if not self.whisper.available:
                return {"ok": False, "error": "whisper.cpp or its model is missing"}
            if not self.capture or self.capture.poll() is not None:
                return {"ok": False, "error": "the microphone is not being captured (barch voice log)"}
            if self.desktop.locked():
                return {"ok": False, "error": "the session is locked", "locked": True}
            self.speaker.hush()
            self.dict_buf, self.dict_stop = [], ""
            self.rec_mode = mode
            self.write_state("hearing" if mode == "command" else "dictating", heard="")
            self.speaker.chime("wake")       # the loop drops frames while it plays
            self.dictating = True
            threading.Thread(target=self._dictation_lock, args=(self.dict_buf,), daemon=True).start()
            lang = self.language if mode == "command" else self.dictation_lang()
            log(f"{mode}: start, language", lang)
            return {"ok": True, "dictating": True, "action": "start", "language": lang}

    def _dictation_lock(self, mine: list):
        """A forgotten dictation would go on recording: locking the session cancels it."""
        while self.dictating and self.dict_buf is mine:
            if self.desktop.locked():
                with self.dict_lock:
                    if self.dictating and self.dict_buf is mine:
                        self.dict_stop = "cancel"
                return
            time.sleep(2)

    def _dictation_done(self, pcm: bytes, why: str):
        idle = "ready"
        if why == "cancel" or len(pcm) // BYTES_PER_FRAME < int(self.cfg["utterance_min_ms"] / 20):
            log("dictation: nothing to write" + (" (cancelled)" if why == "cancel" else ""))
            self.write_state(idle, heard="")
            self.speaker.chime("fail")
            return
        lang = self.dictation_lang()
        self.write_state("transcribing", heard="…")
        secs = len(pcm) / RATE / 2
        t0 = time.time()
        with self.worklock:
            text = self.whisper.transcribe(pcm, lang, prompt=str(self.cfg["dictation_prompt"]),
                                           timeout=max(60.0, secs * 2), suppress_nst=True)
        text = " ".join(text.split())
        log(f"dictation: {secs:.1f}s of audio, {len(text)} chars in {time.time() - t0:.1f}s [{self.whisper.detected}]")
        if not text or self.hallucinated(text) or normalize(text) in ("barch", ""):
            self.write_state(idle, heard="")
            self.speaker.chime("fail")
            return
        if self.desktop.locked():            # never type into the lock screen
            log("dictation: session locked, text dropped")
            self.write_state(idle, heard="")
            return
        out = str(self.cfg["dictation_output"])
        t1 = time.time()
        typed = out in ("type", "both") and type_text(text)
        if typed:
            log(f"dictation: typed in {time.time() - t1:.2f}s")
        if out in ("clipboard", "both") or not typed:
            try:
                subprocess.run(["wl-copy", "--", text], timeout=5, check=False,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            except (OSError, subprocess.TimeoutExpired) as e:
                log("dictation: wl-copy failed:", e)
            if not typed:
                subprocess.Popen([str(BARCH), "notify", "Dictation", "Copied to the clipboard: " + text[:200],
                                  "--app", "barch-voice"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.write_state(idle, heard="")     # typed and copied already: the state file keeps none of it
        self.speaker.chime("ok")

    # -- one sentence
    # -- commands
    def _command_done(self, pcm: bytes, why: str):
        try:
            self._command(pcm, why)
        except Exception as e:  # noqa: BLE001
            log("command failed:", e)
            self.write_state("ready")
            self.speaker.chime("fail")

    def _command(self, pcm: bytes, why: str):
        if why == "cancel" or len(pcm) // BYTES_PER_FRAME < int(self.cfg["utterance_min_ms"] / 20):
            log("command: nothing to do" + (" (cancelled)" if why == "cancel" else ""))
            self.write_state("ready", heard="")
            self.speaker.chime("fail")
            return
        self.write_state("processing", heard="…")
        with self.worklock:
            text = " ".join(self.whisper.transcribe(pcm, self.language, timeout=max(60.0, len(pcm) / RATE), suppress_nst=True).split())
            lang = self.whisper.detected if self.language == "auto" else self.language
        if lang not in LANGUAGES or lang == "auto":
            lang = "pt"
        if not text or self.hallucinated(text):
            log("command: nothing was said", f"({text})" if text else "")
            self.write_state("ready", heard="")
            self.speaker.chime("fail")
            return
        log("command" + (f" [{lang}]:" if lang != "pt" else ":"), text)
        self.run_text(text, lang)

    def hallucinated(self, text: str) -> bool:
        """whisper's answers to silence: the prompt itself, 'Obrigado', subtitle credits."""
        t = normalize(text)
        if not t:
            return False
        prompt = {normalize(x) for x in re.split(r"[.!?]", self.cfg["whisper_prompt"]) if normalize(x)}
        return t in prompt or t in HALLUCINATIONS

    def run_text(self, text: str, lang: str = "pt") -> dict:
        """A sentence as whisper wrote it: the agent asked for by name, the table, or Claude."""
        with self.cmdlock:
            if self.desktop.locked():
                log("ignored (session locked)")
                self.write_state("ready", heard="")
                return {"matched": False, "say": "", "locked": True}
            self.write_state("processing", heard=text)
            command = strip_fillers(normalize(text)) if lang == "pt" else text
            task = agent_task(text) if lang == "pt" else None
            if task:
                self.intents.pending = None
                res = self.open_agent(task)
            elif lang == "pt":
                res = self.intents.handle(command)
            else:
                res = self.intents.answer_pending(command, lang) or {"matched": False}
            if not res.get("matched"):
                self.intents.pending = None
                if len(command.split()) <= 2 and yes_no(command) is not None:
                    res = {"matched": False, "say": "", "ok": False, "ignored": True}      # nothing was asked
                elif self.cfg["claude"] and shutil.which("claude"):
                    res = self.ask_claude(text, lang=lang)
                    self.note_unmatched(command, res)
                else:
                    res = {"matched": False, "say": msg(lang, "unknown"), "ok": False}
            return self.finish(command, res, lang)

    def note_unmatched(self, command: str, res: dict):
        with UNMATCHED.open("a") as f:
            f.write(f"{datetime.now():%Y-%m-%d %H:%M} | {command} | {res.get('say', '')[:120]}\n")

    def finish(self, command: str, res: dict, lang: str = "pt") -> dict:
        """How it went: spoken, or a notification without a voice for it, or a chime when there is nothing to say."""
        with HISTORY.open("a") as f:
            f.write(f"{datetime.now():%Y-%m-%d %H:%M:%S} | {command} | {res.get('intent', '-')} | {res.get('say', '')[:160]}\n")
        say = (res.get("say") or "").strip()
        self.intents.note(command, say)
        if res.get("intent") == "confirm" and self.intents.pending:
            threading.Timer(float(self.cfg["confirm_s"]) + 0.5, self.write_state).start()      # the window goes when it expires
            if not self.dictating:
                self.speaker.chime("wake")
        elif say:
            self.write_state("speaking", heard=command, said=say)
            # a sound would leave a hole in a dictation started meanwhile
            if self.dictating or not self.speaker.say(say, lang):
                subprocess.Popen([str(BARCH), "notify", "Voice", say, "--app", "barch-voice"],
                                 stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        elif res.get("sound", "default") is not None and self.cfg["confirm_sound"] and not self.dictating:
            self.speaker.chime("ok" if res.get("ok", res.get("matched", True)) else "fail")
        self.write_state("ready", heard=command, said=say)
        return res

    def answer(self, yes: bool, which: int | None = None) -> dict:
        """The confirmation window's buttons (`voice.py confirm`)."""
        with self.cmdlock:
            p = self.intents.pending
            if not p or time.time() >= p[0] or (which and which != p[3]):
                self.write_state()
                return {"ok": False, "error": "nothing to confirm"}
            self.intents.pending = None
            self.write_state("processing" if yes else "ready")      # the window goes first: it holds the keyboard
            if not yes:
                log("confirm: no")
                return {"ok": True, "confirmed": False}
            if self.desktop.locked():
                self.write_state("ready")
                return {"ok": False, "error": "the session is locked", "locked": True}
            log("confirm: yes")
            time.sleep(0.25)
            try:
                res = p[1]()
            except Exception as e:  # noqa: BLE001
                log("confirmed, then failed:", e)
                res = {"matched": True, "say": "Deu erro: " + str(e)[:80], "ok": False}
            res = self.finish("sim", res)
            return {"ok": res.get("ok", True), "confirmed": True}

    # -- the agent: a terminal with Claude Code
    def agent_folder(self, project: str, task: str) -> Path:
        """The project Claude named, or the one the task names ("no fragmenta"), or agent_dir."""
        self.desktop.refresh()
        projects = self.desktop.projects
        q = normalize(project)
        if q == "home":
            return HOME
        hit = projects.get(q) or (fuzzy(q, projects, cutoff=0.8) if q else None)
        if not hit:
            t = fix_names(normalize(task))
            for name in sorted(projects, key=len, reverse=True):
                if re.search(r"\b(?:no|na|do|da|em|projeto|repositorio|repo|pasta) (?:projeto )?" + re.escape(name) + r"\b", t):
                    hit = projects[name]
                    break
        return Path(hit or self.cfg["agent_dir"]).expanduser()

    def open_agent(self, task: str, project: str = "", lang: str = "pt") -> dict:
        folder = self.agent_folder(project, task)

        def go():
            log("agent in", folder)
            self.intents.watch_launch()
            # its own unit: a terminal started by the daemon itself would die with it
            spawn(["uwsm", "app", "--", self.cfg["terminal"], "-D", str(folder), "-T", f"Claude: {folder.name}",
                   "claude", f"{task}\n\n{AGENT_NOTE}"])
            return {"matched": True, "say": "", "ok": True, "intent": "agent", "folder": str(folder)}
        if DESTRUCTIVE.search(normalize(task)):
            ask = "Vou abrir um agente em {} para: {}" if lang == "pt" else "Open an agent in {} to: {}"
            return self.intents.confirm(ask.format(folder.name, task), go)
        return go()

    # -- Claude fallback
    def ask_claude(self, question: str, confirmed: bool = False, lang: str = "pt") -> dict:
        self.write_state("thinking", heard=question)
        prompt_file = HERE / "fallback.md"
        try:
            prompt = prompt_file.read_text()
        except OSError:
            prompt = "You control Bruno's Hyprland desktop through the `barch` CLI. Answer in one short Portuguese sentence in `say`."
        win = self.desktop.active_window()
        last = next((c for c in self.desktop.clients() if c.get("address") == self.intents.window), None)
        e = LANGUAGES.get(lang) or {}
        ctx = {
            "heard": question,
            "language": "Brazilian Portuguese" if lang == "pt" else f"{e.get('name', lang)} ({lang})",
            "confirmed": confirmed,
            "time": datetime.now().strftime("%A %Y-%m-%d %H:%M"),
            "active_window": {"class": win.get("class"), "title": win.get("title"),
                              "workspace": (win.get("workspace") or {}).get("name")},
            "last_window": {"address": last.get("address"), "class": last.get("class"), "title": last.get("title")} if last else None,
            "recent": [{"heard": h, "said": s} for h, s in self.intents.history],
            "projects": sorted(Path(p).name for p in set(self.desktop.projects.values()))[:40],
        }
        schema = json.dumps({"type": "object", "properties": {"say": {"type": "string"}, "done": {"type": "boolean"},
                                                              "confirm": {"type": "string"}, "agent": {"type": "string"}},
                             "required": ["say", "done"]})
        cmd = ["claude", "-p", "--output-format", "json", "--permission-mode", "dontAsk", "--strict-mcp-config",
               "--json-schema", schema, "--disallowedTools", "Edit", "Write", "NotebookEdit",
               "--allowedTools", *self.cfg["claude_tools"]]
        if self.cfg["claude_model"]:
            cmd += ["--model", self.cfg["claude_model"]]
        full = prompt + "\n\n## Agora\n\n```json\n" + json.dumps(ctx, ensure_ascii=False, indent=2) + "\n```\n"
        env = dict(os.environ, BARCH_VOICE="1")
        try:
            r = subprocess.run(cmd, input=full, capture_output=True, text=True, cwd=str(HOME),
                               timeout=float(self.cfg["claude_timeout_s"]), env=env)
            data = json.loads(r.stdout) if r.stdout.strip() else {}
        except subprocess.TimeoutExpired:
            return {"matched": False, "say": msg(lang, "slow"), "intent": "claude", "ok": False}
        except (json.JSONDecodeError, OSError) as err:
            log("claude:", err)
            return {"matched": False, "say": msg(lang, "noanswer"), "intent": "claude", "ok": False}
        out = data.get("structured_output") or {}
        if data.get("is_error") or not out:
            why = str(data.get("result") or r.stderr or "")[:200]      # not "msg": that is the function used here
            log("claude error:", why)
            if "authenticate" in why.lower() or "login" in why.lower():
                return {"matched": False, "say": msg(lang, "login"), "intent": "claude", "ok": False}
            return {"matched": False, "say": msg(lang, "failed"), "intent": "claude", "ok": False}
        log(f"claude: {out.get('say')!r} confirm={out.get('confirm')!r} agent={out.get('agent')!r} cost={data.get('total_cost_usd')}")
        if data.get("total_cost_usd") is not None:
            try:  # one line per call, what `barch metrics summary` adds up
                with (STATE_DIR.parent / "claude-cost.log").open("a") as f:
                    f.write(f"{int(time.time())} voice {data['total_cost_usd']} {question[:100]}\n")
            except OSError:
                pass
        if (out.get("agent") or "").strip():
            return {**self.open_agent(question, out["agent"], lang), "cost": data.get("total_cost_usd")}
        if out.get("confirm") and not confirmed:
            # something risky: say what it would do and wait for the window (then ask again, confirmed)
            res = self.intents.confirm(out["confirm"].strip(), lambda: self.ask_claude(question, confirmed=True, lang=lang))
            res["cost"] = data.get("total_cost_usd")
            return res
        return {"matched": True, "say": out.get("say", ""), "intent": "claude", "ok": bool(out.get("done", True)),
                "cost": data.get("total_cost_usd")}

    # -- control socket
    def serve(self):
        try:
            SOCKET.unlink()
        except FileNotFoundError:
            pass
        srv = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        srv.bind(str(SOCKET))
        os.chmod(SOCKET, 0o600)
        srv.listen(4)
        srv.settimeout(1.0)
        while not self.stop_event.is_set():
            try:
                conn, _ = srv.accept()
            except socket.timeout:
                continue
            except OSError:
                break
            threading.Thread(target=self._client, args=(conn,), daemon=True).start()
        srv.close()
        try:
            SOCKET.unlink()
        except FileNotFoundError:
            pass

    def _client(self, conn: socket.socket):
        with conn:
            conn.settimeout(600)
            try:
                data = conn.makefile("r").readline()
                req = json.loads(data) if data.strip() else {}
            except (OSError, json.JSONDecodeError) as e:
                conn.sendall(json.dumps({"ok": False, "error": str(e)}).encode() + b"\n")
                return
            try:
                ans = self.command(req)
            except Exception as e:  # noqa: BLE001
                ans = {"ok": False, "error": str(e)}
            try:
                conn.sendall(json.dumps(ans, ensure_ascii=False).encode() + b"\n")
            except OSError:
                pass

    def command(self, req: dict) -> dict:
        c = req.get("cmd")
        if c == "status":
            return {"ok": True, **self.state, "socket": str(SOCKET), "intents": len(self.intents.rules)}
        if c == "say":
            text = req.get("text", "")
            if not self.speaker.available:
                return {"ok": False, "error": "piper-tts (and pw-play) is not installed: nothing can be spoken"}
            self.write_state("speaking", said=text)
            ok = self.speaker.say(text)
            self.write_state("ready")
            return {"ok": ok, "said": text, "error": "" if ok else "piper failed (see barch voice log)"}
        if c == "run":
            lang = self.language if self.language != "auto" else "pt"
            text = req.get("text", "")
            res = self.run_text(text, lang)
            return {"ok": res.get("ok", res.get("matched", False)), **res}
        if c == "confirm":
            return self.answer(req.get("answer") in ("yes", "sim"), req.get("id"))
        if c == "command":
            return self.dictate(req.get("action") or "toggle", "command")
        if c == "dictate":
            return self.dictate(req.get("action") or "toggle")
        if c == "dictation-language":
            if req.get("code"):
                return self.set_dictation_language(req["code"])
            return {"ok": True, **self.language_info()}
        if c == "language":
            if req.get("code"):
                return self.set_language(req["code"])
            return {"ok": True, **self.language_info()}
        if c == "reload":
            self.intents.load()
            self.desktop.refresh(force=True)
            return {"ok": True, "intents": len(self.intents.rules)}
        if c == "stop":
            threading.Thread(target=self.shutdown, daemon=True).start()
            return {"ok": True}
        return {"ok": False, "error": f"unknown command {c!r}"}

    # -- lifecycle
    def shutdown(self, *_):
        if self.stop_event.is_set():
            return
        self.stop_event.set()
        try:
            if self.capture and self.capture.poll() is None:
                self.capture.terminate()
        except Exception:  # noqa: BLE001
            pass
        self.whisper.stop()
        self.write_state("off")

    def main(self):
        if np is None:
            log("python-numpy is missing")
            self.write_state("error", error="python-numpy is missing")
            return 1
        signal.signal(signal.SIGTERM, self.shutdown)
        signal.signal(signal.SIGINT, self.shutdown)
        log("whisper:", self.whisper.model or "no model", "| piper:", "yes" if self.speaker.available else "no",
            "| claude:", "on" if self.cfg["claude"] else "off")
        if not self.whisper.available:
            self.write_state("error", error="whisper.cpp or its model is missing (see docs/voice.md)")
        self.whisper.start()
        self.ensure_voice(self.language)
        threading.Thread(target=self.serve, daemon=True).start()
        self.desktop.refresh(force=True)
        try:
            self.listen()
        finally:
            self.shutdown()
        return 0


# ---------------------------------------------------------------- client

def match(argv: list[str]) -> int:
    """voice.py match "sentence": which intent would run, without the daemon and without running it."""
    if not argv:
        print("usage: voice.py match <text>", file=sys.stderr)
        return 2
    cfg = dict(DEFAULTS)
    try:
        cfg.update(json.loads((HERE / "config.json").read_text()))
    except (OSError, json.JSONDecodeError):
        pass
    desktop = Desktop(cfg)
    desktop.refresh(force=True)
    intents = Intents(cfg, desktop, None, lambda q: {"matched": False, "say": "", "intent": "claude", "question": q})
    intents.dry = True
    task = agent_task(" ".join(argv))
    res = {"matched": True, "intent": "agent", "kind": "agent", "say": "", "task": task} if task else intents.handle(" ".join(argv))
    if not res.get("matched"):
        res = {"matched": False, "intent": "claude" if cfg["claude"] else None, "normalized": strip_fillers(normalize(" ".join(argv)))}
    print(json.dumps(res, ensure_ascii=False))
    return 0 if res.get("matched") else 1


def languages() -> int:
    """voice.py languages: every language with its voice and whether that voice is downloaded."""
    cfg = dict(DEFAULTS)
    try:
        cfg.update(json.loads((HERE / "config.json").read_text()))
    except (OSError, json.JSONDecodeError):
        pass
    sp = Speaker.__new__(Speaker)
    sp.cfg, sp.dir = cfg, Path(cfg["tts_dir"]).expanduser()
    out = []
    for code, e in LANGUAGES.items():
        v = sp.voice_for(code) if code != "auto" else ""
        out.append({"code": code, "name": e.get("name"), "native": e.get("native"), "voice": v or None,
                    "downloaded": bool(v and sp.voice_model(v)), "commands": code == "pt"})
    print(json.dumps({"ok": True, "languages": out}, ensure_ascii=False))
    return 0


def client(argv: list[str]) -> int:
    cmd = argv[0]
    req = {"cmd": cmd}
    if cmd in ("language", "dictation-language") and len(argv) > 1:
        req["code"] = argv[1]
    if cmd == "confirm":
        req["answer"] = argv[1] if len(argv) > 1 else ""
        req["id"] = int(argv[2]) if len(argv) > 2 and argv[2].isdigit() else None
    if cmd in ("dictate", "command") and len(argv) > 1:
        req["action"] = argv[1]
    if cmd in ("say", "run"):
        if len(argv) < 2:
            print(f"usage: voice.py {cmd} <text>", file=sys.stderr)
            return 2
        req["text"] = " ".join(argv[1:])
    try:
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
            s.settimeout(float(os.environ.get("BARCH_VOICE_TIMEOUT", "180")))
            s.connect(str(SOCKET))
            s.sendall(json.dumps(req).encode() + b"\n")
            data = s.makefile("r").readline()
    except (OSError, ConnectionError) as e:
        print(json.dumps({"ok": False, "error": f"barch-voice is not running ({e})"}))
        return 3
    print(data.strip())
    try:
        return 0 if json.loads(data).get("ok") else 1
    except json.JSONDecodeError:
        return 1


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] in ("status", "say", "run", "reload", "stop", "language",
                                                 "dictate", "command", "confirm", "dictation-language"):
        sys.exit(client(sys.argv[1:]))
    if len(sys.argv) > 1 and sys.argv[1] == "languages":
        sys.exit(languages())
    if len(sys.argv) > 1 and sys.argv[1] == "match":
        sys.exit(match(sys.argv[2:]))
    if len(sys.argv) > 1 and sys.argv[1] not in ("daemon",):
        print(__doc__)
        sys.exit(2)
    sys.exit(Voice().main())
