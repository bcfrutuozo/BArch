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
    *) usage_error "wow last|list|show|hide" ;;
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

cmd_armory() {
  local out rc=0 explain=0 mode exe
  case "${1:-}" in
    simc) python3 -I "$REPO/agent/wow_simc.py" update; return ;;
    addon) python3 -I "$REPO/agent/wow_simc.py" addon; return ;;
    sim) armory_sim; return ;;
    week) armory_week "${2:-}"; return ;;
  esac
  [[ ${1:-} != explain ]] || { explain=1; shift; }
  mode=${1:-raid}
  [[ $mode =~ ^(raid|mm|solo|2v2|3v3|blitz)(/[a-z]+)?$ ]] || usage_error "armory [raid|mm|solo|2v2|3v3|blitz] · armory explain [mode] · armory sim|simc|addon|week"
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
