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
cmd_armory() {
  local out rc=0 explain=0 mode exe
  [[ ${1:-} != explain ]] || { explain=1; shift; }
  mode=${1:-raid}
  [[ $mode =~ ^(raid|mm|solo|2v2|3v3|blitz)$ ]] || usage_error "armory [raid|mm|solo|2v2|3v3|blitz] · armory explain [mode]"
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
