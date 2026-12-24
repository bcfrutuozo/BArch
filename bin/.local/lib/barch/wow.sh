# shellcheck shell=bash
# barch: wow: the last boss fights of World of Warcraft, from the game's combat log (agent/wow.py, quickshell/wow); armory: the
# character next to the best of its spec.
# Sourced by bin/.local/bin/barch, which defines the globals ($PROG, $JSON, $REPO, $STATE, $BARCH).

cmd_wow() {
  local out rc=0
  case ${1:-last} in
    show)
      out=$(python3 -I "$REPO/agent/wow.py" last) || { show "$out" '.error'; return 1; }
      ipc wow open; show "$OUT" '"shown on the side monitor"' ;;
    hide) ipc wow hide; show "$OUT" '"hidden"' ;;
    last)
      out=$(python3 -I "$REPO/agent/wow.py" last) || rc=$?
      show "$out" 'if .ok then .fight | "\(.boss) (\(.difficulty)), \(if .kill then "kill" else "wipe at \(.boss_hp)%" end), \(.seconds)s, \(.dps) dps, #\(.rank) of \(.players)\n" + (.tips | map("  - " + .) | join("\n")) else .error end'
      return "$rc" ;;
    list)
      out=$(python3 -I "$REPO/agent/wow.py" list)
      show "$out" '.fights[] | "\(.start | strflocaltime("%Y-%m-%d %H:%M"))  \(.boss) (\(.difficulty)) #\(.try)  \(if .kill then "kill" else "\(.boss_hp)%" end)  \(.seconds)s  \(.dps) dps  waste \(.holy_power.pct // "-")%"' ;;
    arena)
      out=$(python3 -I "$REPO/agent/wow.py" arena) || rc=$?
      show "$out" 'if .ok then .fight | "\(.bracket) against \(.vs | join(" + ")): \(if .won == true then "won" elif .won == false then "lost" else "no result" end), \(.seconds)s\n" + (.tips | map("  - " + .) | join("\n")) else .error end'
      return "$rc" ;;
    *) usage_error "wow last|list|arena|show|hide" ;;
  esac
}

# armory [mode] · armory explain [mode]: my character against the best of its spec (quickshell/armory, agent/wow_armory.py).
# The window is a program of control/, the same on Windows; one already open comes to the front
# every combination of what the character owns, in SimulationCraft; the progress goes to stderr
armory_sim() {
  local line out=""
  while IFS= read -r line; do
    if [[ $(jq -r .type <<<"$line") == progress ]]; then jq -r '"\(.done)/\(.of) \(.text)"' <<<"$line" >&2; else out=$line; fi
  done < <(python3 -I "$REPO/agent/wow_sim.py" run)
  [[ $(jq -r '.type // ""' <<<"$out") == "done" ]] || die 1 "$(jq -r '.error // "no answer"' <<<"${out:-null}")"
  show "$(jq -c .result <<<"$out")" 'def sign: (if . > 0 then "+" else "" end) + "\(.)%"; def set: (if .changes == [] then "keep the gear" else ([.changes[] | "\(.slot): \(.name)"] | join(", ")) end) + "; " + (if .talents.change then "talents: \(.talents.name)" else "keep the talents" end);
    (.fights[] | "\(.name): \(.worn) -> \(.best) (\(.gain | sign)). \(set)"), (.rounded | to_entries[] | "one set for \(if .key == "mm" then "Mythic+" else "raid" end): \(.value.gain | sign). \(.value | set)")'
}

# the week of every spec (agent/wow_week.py); what changed for the ones I play is told once
armory_week() {
  local line out="" rc=0 news
  [[ ${1:-} == "" || $1 == --force ]] || usage_error "armory week [--force]"
  while IFS= read -r line; do
    if [[ $(jq -r .type <<<"$line") == progress ]]; then [[ ! -t 2 ]] || jq -r '"\(.done)/\(.of) \(.text)"' <<<"$line" >&2; else out=$line; fi
  done < <(python3 -I "$REPO/agent/wow_week.py" update ${1:+"$1"})
  if [[ $(jq -r '.type // ""' <<<"$out") != "done" ]]; then
    [[ $out != *"cannot be reached"* ]] || rc=75
    die "$((rc ? rc : 1))" "$(jq -r '.error // "no answer"' <<<"${out:-null}")"
  fi
  news=$(jq -r '.news | join("\n")' <<<"$out")
  if [[ $news && $(jq -r .new <<<"$out") == true ]]; then
    "$REPO/bin/.local/bin/barch" notify "WoW: what changed this week" "$news" --app "BArch Armory" --action "Open=barch armory raid/week" >/dev/null || true
  fi
  show "$out" 'if .new then "week of \(.week) read" + (if .news == [] then ": nothing changed for the specs I play" else "\n" + (.news | join("\n")) end) else "week of \(.week): already kept" end'
}

# what is left of the week, from the addon's file
armory_vault() {
  local out rc=0
  out=$(python3 -I "$REPO/agent/wow_collection.py" vault) || rc=$?
  show "$out" 'if .ok then (if .left == [] then "nothing left this week" else .left[] end) else .error end'
  return "$rc"
}

# the combat logs: which there are, the old ones packed (agent/wow_archive.py), one of them back as a text
armory_logs() {
  local out rc=0
  case "${1:-}" in
    "") out=$(python3 -I "$REPO/agent/wow_archive.py" list) || rc=$?
      show "$out" '(.logs[] | "\(.at | strflocaltime("%d/%m/%Y %H:%M"))  \(.size / 1048576 | round) MB\t\(.name)\(if .packed then "  packed" else "" end)")' ;;
    pack) out=$(python3 -I "$REPO/agent/wow_archive.py" pack) || rc=$?
      show "$out" 'if .ok then "\(.count) packed: \(.before / 1048576 | round) MB are now \(.after / 1048576 | round) MB" else .error end' ;;
    unpack) [[ ${2:-} ]] || usage_error "armory logs unpack <name>"
      out=$(python3 -I "$REPO/agent/wow_archive.py" unpack "$2") || rc=$?
      show "$out" 'if .ok then .file else .error end' ;;
    *) usage_error "armory logs [pack|unpack <name>]" ;;
  esac
  return "$rc"
}

# the key of Warcraft Logs' API, kept out of the repo and tried once
armory_key() {
  local id secret file="$HOME/.config/barch/warcraftlogs.json" out
  [[ -t 0 ]] || die 1 "run it in a terminal, it asks for the key"
  echo "Create a client at https://www.warcraftlogs.com/api/clients/ (any name; redirect URL: http://localhost)."
  read -rp "Client ID: " id
  read -rsp "Client secret: " secret; echo
  [[ -n $id && -n $secret ]] || die 1 "the ID and the secret are needed"
  (umask 077; mkdir -p "${file%/*}"; printf '%s\n%s' "$id" "$secret" | jq -Rs 'split("\n") | {id: .[0], secret: .[1]}' >"$file")
  out=$(python3 -I "$REPO/agent/wow_logs.py") || { rm -f "$file"; die 1 "$(jq -r .error <<<"$out")"; }
  echo "Connected: the raid mode now counts the top 50 raiders of Warcraft Logs."
}

cmd_armory() {
  local out rc=0 explain=0 mode exe
  case "${1:-}" in
    simc) python3 -I "$REPO/agent/wow_simc.py" update; return ;;
    addon) python3 -I "$REPO/agent/wow_simc.py" addon; return ;;
    sim) armory_sim; return ;;
    week) armory_week "${2:-}"; return ;;
    vault) armory_vault; return ;;
    key) armory_key; return ;;
    logs) armory_logs "${2:-}" "${3:-}"; return ;;
  esac
  [[ ${1:-} != explain ]] || { explain=1; shift; }
  mode=${1:-raid}
  [[ $mode =~ ^(raid|mm|solo|2v2|3v3|blitz)(/[a-z]+)?$ ]] || usage_error "armory [raid|mm|solo|2v2|3v3|blitz] · armory explain [mode] · armory sim|simc|addon|week|vault|key|logs"
  mode=${mode%%/*}                                # the window also takes a tab: raid/week
  if [[ $explain == 1 ]]; then
    out=$(python3 -I "$REPO/agent/wow_armory.py" explain --mode "$mode") || rc=$?
    show "$out" 'if .ok then .text else .error end'
    return "$rc"
  elif [[ $JSON == 1 ]]; then
    out=$(python3 -I "$REPO/agent/wow_armory.py" sheet --mode "$mode" --fresh) || rc=$?
    show "$out" '.'
    return "$rc"
  fi
  if [[ $OSTYPE == msys* || $OSTYPE == cygwin* ]]; then
    exe=$REPO/control/build/windows/dist/barch-armory.exe
    [[ -x $exe ]] || die 1 "the Armory is not built: control\\build-windows.bat"
    "$exe" ${1:+"$1"} >/dev/null 2>&1 &
    disown
    return
  fi
  exe=$REPO/control/build/linux/barch-armory
  [[ -x $exe ]] || die 1 "the Armory is not built: barch control build"
  setsid -f uwsm app -- "$exe" ${1:+"$1"} >/dev/null 2>&1
}

# perf · perf browse · perf on|off: the games' sessions barch-lightsd records (agent/perf.py, docs/performance.md)
cmd_perf() {
  local out rc=0
  case ${1:-text} in
    text)
      if ((JSON)); then python3 -I "$REPO/agent/perf.py" list; else python3 -I "$REPO/agent/perf.py" text; fi ;;
    browse) control_open performance/compare ;;
    on|off)
      out=$(python3 -I "$REPO/agent/perf.py" record "$1") || rc=$?
      show "$out" "\"games are recorded: $1\""
      return "$rc" ;;
    *) usage_error "perf [browse|on|off]" ;;
  esac
}
