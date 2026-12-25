# Voice

Voice commands (**Super+B**) and dictation (**Super+D**): the bar's microphone and the daemon behind them.

## Commands

**Super+B** starts listening (a chime, the bar's microphone pulses in the accent color) and Super+B again ends it;
**Super+Shift+B** cancels. The tile **Voice** in the Control Center does the same. There is no wake word: until
2026-12-22 a sentence had to start with "barch", which whisper kept writing some other way (no command got through in the
last month it was on). What was said takes one of three ways:

1. **The table** (`voice/commands.json`): the usual commands, at once and without AI ("aumenta o volume", "abre o Spotify").
2. **Claude, in the background**: what the table does not know but fits in one go ("qual janela usa mais memória?", "abre
   o Spotify e aumenta o volume"). He does it, or answers in one sentence.
3. **An agent**: real work (code, files, something to investigate). A terminal opens with Claude Code in the right folder,
   already working on what was said, word for word. Claude tells 2 from 3 in some two seconds (`voice/fallback.md`), and names the
   project; **"agente, ..."** at the start skips the question. The folder is the project named ("no Fragmenta"), else
   `agent_dir` (`~/BArch`).

**Confirmation window** (`voice/VoiceConfirm.qml`): closing a window, suspend, reboot, shutdown, what Claude finds
risky (dropping the VPN, deleting, clearing, changing monitors) and an agent asked to delete something only happen
after it says so. Cancel is the selected button, since the question may come up while something else is being typed;
arrows or Tab, Enter, Esc, or "sim" said with Super+B. It goes away after `confirm_s` (60 s), having done nothing.
An agent is also told to ask before deleting, overwriting or publishing.

The microphone in the bar: dim at rest, pulsing in the accent color while it listens, steady while it understands,
slowly pulsing while Claude works, green while it speaks, red and pulsing for a dictation, crossed out when
whisper.cpp or the microphone is missing. It never shows text (`barch voice status` does, for commands). A click
opens its panel: the **language** of the commands (a list with a filter: every language whisper knows, see
[The daemon](#the-daemon)) and the one of the dictation.

## Dictation

**Super+D** starts a dictation: a chime, the bar's microphone turns red and pulses, and everything the
fifine hears is recorded, whatever command is still running. Super+D again ends it (with `dictation_end_ms`
above 0, so does that much silence after you spoke); whisper then transcribes the whole recording at
once (punctuation included, up to `dictation_max_s`, 30 minutes) and the text is **typed into the focused window** and
copied to the clipboard (`dictation_output`: `type`, `clipboard` or `both`, the default). `voice/typist.py` types it: a
virtual keyboard of its own that sends 8 characters every 8 ms, as on Windows (measured: 0.33 s for 317 characters,
against 1.33 s with `wtype`, which waits on every key and stays as the fallback). Not pasted: a paste shows all at
once, and terminal apps such as Claude Code fold it into "[Pasted text]". It waits for
Super, Ctrl and Alt to be up (`hypr/conf/held.lua` keeps track of them) before the first character and between bursts: with
Super still down each letter ran its shortcut (terminals, Thunar, the microphone recording). One held for 5 s: the
text only goes to the clipboard, with a notification. A chime
says it is done; a low one that nothing was heard (`dictation_wait_s` above 0: it gives up by itself after that long).
**Super+Shift+D** cancels it without writing anything. With the service stopped, it (and Super+B) starts it first;
nothing in the bar turns the service off, only `barch voice off`. It does not work while the session is locked (locking
cancels it), and nothing is typed if it locks before the text is ready. The bar shows
no text for a dictation, neither while it records nor after, and the state file keeps none: only the microphone, red and pulsing.

**Language.** By default the dictation uses the language of the commands (`follow`), so
changing that one changes both; the microphone's panel (a click) has a second field, **Dictation
(Super+D)**, with the same list plus "Same as the commands", to fix another one (`barch voice dictate
lang en`). **Automatic** lets whisper detect the language of each dictation. `dictation_prompt` in
`config.json` can hold the names and jargon whisper should spell your way.

```bash
barch voice dictate                   # toggle (what Super+D runs) · start · stop · cancel
barch voice dictate lang [<code>|follow|list]
```

### On Windows

`control/dictation/` (a tray app in .NET) is the same dictation there: **Win+D** starts and ends it,
**Win+Shift+D** cancels, and the text is typed into the focused window and copied to the clipboard. There is
no voice command, only the dictation, and the microphone is open only while it records. Both run whisper.cpp's
`whisper-server`, kept warm, on CUDA, with the same model (`large-v3-turbo-q5_0`), temperature 0, non-speech
tokens suppressed (`suppress_nst`) and the same list of sentences whisper writes to silence, and both end only with
the shortcut or after 30 minutes. They differ in:

| | Linux (`voice.py`) | Windows (`control/dictation`) |
|---|---|---|
| whisper.cpp | Arch's `whisper-cpp` + `ggml-cuda` | the release pinned in `install.ps1` (CUDA 12.4) |
| The text is typed by | `voice/typist.py`, 8 characters at a time | `SendInput`, 8 characters at a time |
| Settings | `quickshell/voice/config.json` | `%LOCALAPPDATA%\Dictation\config.json` |

Without `ggml-cuda` (or when it does not load) Linux still works, on the CPU and slowly, and nothing says so.
To check there: `nvidia-smi` lists `whisper-server` while the service runs.

Install or update, in an administrator PowerShell (needs the .NET SDK; the first run downloads whisper.cpp and
the model, 1.3 GB, checked against pinned hashes, and creates the task that starts it elevated at logon):

```powershell
powershell -ExecutionPolicy Bypass -File control\dictation\install.ps1
```

## The daemon

`barch-voice.service` (`quickshell/voice/voice.py`) keeps the fifine open through PipeWire (its own
node, `barch-voice`, which the privacy indicator ignores) so a recording starts at once; outside of one, what comes in is
dropped unread. Everything but Claude runs on this machine. A command is transcribed whole by
[whisper.cpp](https://github.com/ggml-org/whisper.cpp) (`whisper-server`, kept warm, on the GPU
through `ggml-cuda`) and goes through
`commands.json`, a table of intents in Portuguese (regexes over the sentence normalized to lower
case without accents, fillers like "por favor" removed) that reach `barch`, `hyprctl dispatch`,
`uwsm app`, `wpctl`, `playerctl` and the bar's IPC without any AI: themes and palettes, wallpapers,
HDR and SDR brightness, side monitor, caffeine, night light, Do Not Disturb, Anonymous Mode and VPN
(with the region: "entra no modo anônimo na alemanha"), windows (close, fullscreen, float, minimize,
pin, swap, focus), workspaces (go, move, next, scratchpad), volume and media, apps ("abre o spotify",
by the name in its `.desktop`, plus the aliases in `app_aliases`: navegador, terminal, arquivos,
mixer, pacotes…), projects ("abre o claude no fragmenta" opens a terminal in `~/Source/Fragmenta`
running `claude`; also a plain terminal, Neovim or the folder of any repo under `~/Source`,
`~/Projects` and `~/BArch`), the bar (launcher, clipboard, notes, shortcuts, overview), lock, suspend,
reboot and shutdown, the time, the date,
the agenda, updates, disk, what is playing, reminders ("me lembra em dez minutos de tirar o bolo"
through `systemd-run`). A sentence of more than fourteen words (but a reminder), or an "abre ..." with more in it than the name of an
app, is not for the table.

What the table does not know goes to **Claude** (`claude -p`, `dontAsk`, the tools limited to `barch`,
`hyprctl`, `uwsm app`, `qs ipc`, `wpctl`, `playerctl`, `xdg-open`, `systemctl --user` and
reading; `voice/fallback.md` is the prompt, `claude_model` in `config.json` the model, Sonnet by
default), who acts and answers with one sentence, or answers `agent` for real work. Those
sentences are logged in `~/.local/state/barch/voice/unmatched.log`, which is where new intents come
from. He gets the previous exchanges as context ("como está o tempo" … "e amanhã?"). "Ele", "ela", "essa
janela", "isso" are the window it opened or acted on last ("abre o spotify" … "coloca ele no
workspace dois" … "fecha ele"; the window of an app just launched is found by watching for the
new client), and windows can be named ("fecha o spotify", "volta pro brave", "cadê o terminal":
class, alias or a word of the title). "Mais", "menos", "de novo" repeat the last command a step
further or in the other direction (volume, SDR brightness, tracks, workspaces: `adjust`,
`inverse` and `direction` in `commands.json`); the same answer twice in a row becomes a chime. When
the fallback is about to do something he may regret, Claude does not act: he answers with
`confirm`, the window asks, and only then the request goes back, confirmed. Answers are spoken with [Piper](https://github.com/OHF-Voice/piper1-gpl) (`pt_BR-faber-medium`,
downloaded once into `~/.local/share/piper`); commands that need no answer only get a short chime
(`confirm_sound` in `config.json`), the ones that do (anonymous mode, VPN, the time, errors) a
sentence. Without Piper, or while a dictation is on, an answer is a
notification. While the session is locked every sentence is ignored.

**Other languages.** The microphone's panel in the bar has a **Language** list with
a filter, the same as `barch voice lang <code>`: Portuguese, Automatic, and every other language
whisper knows (`voice/languages.json`: whisper's hundred, each with the Piper voice that speaks
it, null for the ones Piper has no voice for). The choice is kept in
`~/.local/state/barch/voice/language` and goes to whisper with every sentence. Only Portuguese
has the command table: in any other language the sentence goes, as whisper wrote it, to Claude,
who acts and answers in that language (`language` in the context of `fallback.md`, the
"Confirm?" question written by him too), read by that language's voice, downloaded with
`piper_tts.download_voices` the first time the language is picked (a few seconds; a language
without a voice answers in a notification). **Automatic** takes the language whisper detects: Portuguese uses the table, anything else goes to Claude
(a short command can be detected as the wrong language, which is why it is not the default).
`tts_voices` in `config.json` (`{"en": "en_US-lessac-high"}`) picks another voice for a language.

```bash
barch voice setup --install        # whisper-cpp, ggml-cuda, the model (AUR), piper-tts (AUR), the pt_BR voice
barch voice match "liga o hdr"     # hdr (exec): barch hdr on        — tests commands.json, runs nothing
barch voice test "que horas são"   # runs it for real, as if heard
barch voice say "Pronto."          # the voice
barch voice status · log · reload
barch voice command [start|stop|toggle|cancel]    # Super+B
barch voice confirm yes|no         # the confirmation window
BARCH_VOICE_DEBUG=1 python3 quickshell/.config/quickshell/voice/voice.py   # in a terminal
```

Packages: `whisper-cpp` and `ggml-cuda` (extra), `whisper.cpp-model-large-v3-turbo-q5_0` and
`piper-tts` (AUR); another ggml model works with `whisper_model` in `config.json`. The microphone (`mic_target`, empty = default source) and the Claude
fallback (`claude: false` turns it off) are in `config.json`. `whisper_prompt` must stay empty or free of commands: whisper
writes the prompt back word for word when it hears only noise (that is how a keyboard click once closed a window); what
it writes to silence ("Obrigado", subtitle credits) is dropped. `voice/tests/test_command.py` covers the three ways and
the confirmations on a fake desktop. A new
command is an entry in `commands.json`: `patterns` (what is said, normalized), a `kind` (`exec`, `spawn`, `hypr`, `app`,
`project`, `palette`, `scene`, `region`, `confirm`, `say`, `remind`, `claude`…) and what to run, with
`{group}` placeholders from the pattern's named groups (`n_` prefix: a number, in words or digits);
`barch voice reload` picks it up. The state the bar shows is `~/.local/state/barch/voice/state.json`;
every sentence handled is appended to `history.log` there.
