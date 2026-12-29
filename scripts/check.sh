#!/usr/bin/env bash
# Checks the repo before a save. sync.sh runs it first (BARCH_NO_CHECK=1 skips it); on its own:
#   ./scripts/check.sh
# - every shell script: bash -n and shellcheck (warnings and up), barch's sourced modules included
# - the Wi-Fi backend (quickshell/network/wifi.py) and its tests
# - QML: scripts/qml-check.sh (qmldir complete, no broken links, the reliable part of qmllint)
# - every Lua file (the Hyprland config): luac -p
# - every JSON file: jq
# - the user units in systemd/: systemd-analyze --user verify
# - every agent task in agent/tasks has its timer listed in packages/user-services.txt
# - the automation code (agent/events.py, agent/nas.py) compiles and its unit tests pass
# - the music pipeline (server/music): its Python compiles and its unit tests pass
# - hyprctl configerrors, when Hyprland is running
# - on Windows, BArch Control's tests (control/test-windows.bat); systemd, the rules' lint and qmllint are Linux's
# Exit 1 when anything fails. Quickshell still reloads on save: its log has the runtime errors.
set -uo pipefail
source "$(dirname "$0")/lib.sh"
cd "$REPO" || exit 1
fail=0
problem() { warn "$*"; fail=1; }
# tracked and untracked files, minus the ignored ones (generated theme files, caches)
# a file deleted and not committed yet is still in the index: skipped
files() { git ls-files -co --exclude-standard -z -- "$@" | while IFS= read -r -d '' f; do [[ ! -e $f && ! -L $f ]] || printf '%s\0' "$f"; done; }

# a Python test suite. On Windows a test module that cannot even be imported there, for a module only Linux has
# (fcntl, os.getuid, time.tzset...) or only the NAS's containers have (numpy), is reported and not failed; a test
# that runs and fails, or any other error, still fails
pytests() {   # pytests <dir>
  local out errors platform
  out=$(python3 -m unittest discover -s "$1" -q 2>&1) && return 0
  ((BARCH_WINDOWS)) || return 1
  grep -q '^FAIL: ' <<<"$out" && return 1
  errors=$(grep -c '^ERROR: ' <<<"$out")
  platform=$(grep -cE "^(ModuleNotFoundError: No module named '(fcntl|termios|pwd|grp|resource|numpy)'|AttributeError: module '(os|time)' has no attribute '(getuid|geteuid|getpgid|setsid|fork|tzset)')" <<<"$out")
  ((errors > 0 && errors == platform && errors == $(grep -c '^ERROR: .*unittest.loader._FailedTest' <<<"$out"))) || return 1
  skip "$1: $errors test module(s) need Linux or the NAS's containers, the rest pass here"
}

step "Shell scripts"
mapfile -t scripts < <(files | xargs -0 file --mime-type 2>/dev/null | awk -F': +' '$2 == "text/x-shellscript" {print $1}')
# sourced modules have no shebang (`# shellcheck shell=bash`): barch's commands in bin/.local/lib/barch
mapfile -t -O "${#scripts[@]}" scripts < <(files 'bin/.local/lib/barch/*.sh' | tr '\0' '\n')
for s in "${scripts[@]}"; do bash -n "$s" || problem "syntax error: $s"; done
if command -v shellcheck >/dev/null; then
  # -x follows `source` (barch → its modules); only the files listed are reported, so the modules are listed too
  shellcheck -x -S warning "${scripts[@]}" || problem "shellcheck"
else
  warn "shellcheck not installed (pacman -S shellcheck): only bash -n"
fi
((fail)) || ok "${#scripts[@]} scripts"

step "Lua (Hyprland config)"
n=0
while IFS= read -r -d '' f; do
  luac -p "$f" || problem "lua: $f"
  n=$((n + 1))
done < <(files '*.lua')
ok "$n files"

step "QML (quickshell)"
if "$REPO/scripts/qml-check.sh"; then ok "qmldir complete, no broken links$( ((BARCH_WINDOWS)) || echo ", qmllint clean")"; else problem "qml (./scripts/qml-check.sh -v for qmllint's whole output)"; fi

step "JSON"
n=0
while IFS= read -r -d '' f; do
  jq -e . "$f" >/dev/null 2>&1 || problem "invalid json: $f"
  n=$((n + 1))
done < <(files '*.json')
ok "$n files"

step "systemd user units"
mapfile -t units < <(files 'systemd/.config/systemd/user/*.service' 'systemd/.config/systemd/user/*.timer' | tr '\0' '\n')
if ((BARCH_WINDOWS)); then
  skip "systemd-analyze is Linux's: verified there"
elif ((${#units[@]})); then
  systemd-analyze --user verify "${units[@]}" || problem "systemd-analyze verify"
  ok "${#units[@]} units"
fi

step "Agent tasks"
for t in agent/tasks/*.md; do
  name=$(basename "$t" .md)
  grep -qx "barch-agent@$name.timer" packages/user-services.txt || problem "agent task $name has no timer in packages/user-services.txt"
done
ok "timers listed"

step "Automation (agent/events.py, agent/nas.py, agent/pfsense.py, agent/disk.py, agent/psu.py, agent/ups.py)"
python3 -m py_compile agent/events.py agent/nas.py agent/pfsense.py agent/disk.py agent/psu.py agent/ups.py agent/diskwatch.py agent/disk_win.py agent/drop.py agent/repo.py bin/.local/lib/barch/whatsapp.py bin/.local/lib/barch/whatsapp_page.py 2>/dev/null || problem "automation: an agent module does not compile"
pytests agent/tests || problem "automation: unit tests fail (python3 -m unittest discover -s agent/tests)"
if ((BARCH_WINDOWS)); then
  skip "the rules' lint loads the daemon, which needs Linux (fcntl): linted there"
else
  python3 -I agent/events.py lint >/dev/null || problem "automation: agent/rules.json has problems (barch rules lint)"
fi
find agent -name __pycache__ -prune -exec rm -rf {} +
((fail)) || ok "compiles, tests pass"

step "Music pipeline (server/music)"
if [ -d server/music ]; then
  python3 -m compileall -q server/music/barch_music >/dev/null || problem "music pipeline: python does not compile"
  pytests server/music/tests || problem "music pipeline: unit tests fail (python3 -m unittest discover -s server/music/tests)"
  find server/music -name __pycache__ -prune -exec rm -rf {} +
  ((fail)) || ok "compiles, tests pass"
fi

step "Voice control (quickshell/voice)"
python3 -m py_compile quickshell/.config/quickshell/voice/voice.py quickshell/.config/quickshell/voice/typist.py 2>/dev/null || problem "voice: voice.py does not compile"
pytests quickshell/.config/quickshell/voice/tests || problem "voice: unit tests fail (python3 -m unittest discover -s quickshell/.config/quickshell/voice/tests)"
find quickshell/.config/quickshell/voice -name __pycache__ -prune -exec rm -rf {} +
((fail)) || ok "compiles, tests pass"

step "Clip (quickshell/clip)"
python3 -m py_compile quickshell/.config/quickshell/clip/clip.py 2>/dev/null || problem "clip: clip.py does not compile"
pytests quickshell/.config/quickshell/clip/tests || problem "clip: unit tests fail (python3 -m unittest discover -s quickshell/.config/quickshell/clip/tests)"
find quickshell/.config/quickshell/clip -name __pycache__ -prune -exec rm -rf {} +
((fail)) || ok "compiles, tests pass"

step "Wi-Fi backend (quickshell/network)"
python3 -m py_compile quickshell/.config/quickshell/network/wifi.py 2>/dev/null || problem "wifi: wifi.py does not compile"
pytests quickshell/.config/quickshell/network/tests || problem "wifi: unit tests fail (python3 -m unittest discover -s quickshell/.config/quickshell/network/tests)"
find quickshell/.config/quickshell/network -name __pycache__ -prune -exec rm -rf {} +
((fail)) || ok "compiles, tests pass"

step "Unraid templates (server/books, server/ai-memory)"
python3 -m py_compile quickshell/.config/quickshell/books/books.py 2>/dev/null || problem "books: books.py does not compile"
for f in server/*/templates/*.xml; do
  [ -e "$f" ] || continue
  python3 -c 'import sys, xml.dom.minidom as m; m.parse(sys.argv[1])' "$f" 2>/dev/null || problem "$f is not valid XML"
done

step "Video pipeline (server/video)"
if [ -d server/video ]; then
  python3 -m compileall -q server/video/barch_video server/video/audit.py >/dev/null || problem "video pipeline: python does not compile"
  pytests server/video/tests || problem "video pipeline: unit tests fail (python3 -m unittest discover -s server/video/tests)"
  find server/video -name __pycache__ -prune -exec rm -rf {} +
  ((fail)) || ok "compiles, tests pass"
fi

step "Torrent statistics (server/torrents)"
if [ -d server/torrents ]; then
  python3 -m compileall -q server/torrents/barch_torrents >/dev/null || problem "torrent statistics: python does not compile"
  pytests server/torrents/tests || problem "torrent statistics: unit tests fail (python3 -m unittest discover -s server/torrents/tests)"
  find server/torrents -name __pycache__ -prune -exec rm -rf {} +
  ((fail)) || ok "compiles, tests pass"
fi

step "Collector (server/collector)"
if [ -d server/collector ]; then
  python3 -m compileall -q server/collector/barch_collector >/dev/null || problem "collector: python does not compile"
  pytests server/collector/tests || problem "collector: unit tests fail (python3 -m unittest discover -s server/collector/tests)"
  find server/collector agent -name __pycache__ -prune -exec rm -rf {} +
  ((fail)) || ok "compiles, tests pass"
fi

step "Cameras (server/frigate)"
if [ -d server/frigate ]; then
  pytests server/frigate/tests || problem "frigate: unit tests fail (python3 -m unittest discover -s server/frigate/tests)"
  find server/frigate -name __pycache__ -prune -exec rm -rf {} +
  ((fail)) || ok "tests pass"
fi

step "qBittorrent router (server/qbrouter)"
if [ -d server/qbrouter ]; then
  python3 -m compileall -q server/qbrouter/barch_qbrouter >/dev/null || problem "qbrouter: python does not compile"
  pytests server/qbrouter/tests || problem "qbrouter: unit tests fail (python3 -m unittest discover -s server/qbrouter/tests)"
  find server/qbrouter -name __pycache__ -prune -exec rm -rf {} +
  ((fail)) || ok "compiles, tests pass"
fi

if ((BARCH_WINDOWS)); then
  step "BArch Control (control/)"
  if out=$(cmd //c "$(cygpath -w "$REPO/control/test-windows.bat")" 2>&1); then
    ok "$(grep -oE '[0-9]+% tests passed.*' <<<"$out")"
  else
    printf '%s\n' "$out" | grep -E 'error|FAILED|Failed|\*\*\*' | head -20
    problem "control: build or tests fail (control\\test-windows.bat)"
  fi
fi

if command -v hyprctl >/dev/null && hyprctl version >/dev/null 2>&1; then
  step "Hyprland"
  errs=$(hyprctl configerrors 2>/dev/null)
  if [[ -n $errs && $errs != "No errors" ]]; then problem "hyprctl configerrors: $errs"; else ok "no config errors"; fi
fi

((fail)) && die "fix the problems above (BARCH_NO_CHECK=1 ./scripts/sync.sh skips the check)"
ok "all checks passed"
