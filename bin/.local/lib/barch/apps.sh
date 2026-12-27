# shellcheck shell=bash
# barch: windows: BArch Control and its System and Packages sections, Files, Mixer, Clip, WhatsApp.
# Sourced by bin/.local/bin/barch, which defines the globals ($PROG, $JSON, $REPO, $STATE, $BARCH).

# center [page] · packages [page]: sections of BArch Control (the NAS and the firewalls are its House)
cmd_center() {
  case ${1:-} in
    nas | firewalls) control_open "house/$1" ;;
    *) control_open "system${1:+/$1}" ;;
  esac
}
cmd_packages() { control_open "packages${1:+/$1}"; }
cmd_mixer() { app_open mixer BARCH_MIXER_PAGE "${1:-}"; }

# control [page] · control build · control sync: BArch Control (control/, C++), built in place
cmd_control() {
  if [[ ${1:-} == build ]]; then bash "$REPO/control/build-linux.sh"; return; fi
  if [[ ${1:-} == sync ]]; then "$REPO/control/build/linux/barch-lightsd" --sync; return; fi
  control_open "${1:-}"
}

# files [folder or file]: the file manager (control/src/files); an open window takes it in a new tab
# files inside <archive>: a zip, 7z, tar... as a folder
# files integrate on|off|status: the other programs' dialogs, "show in folder" and the default for folders (Linux)
cmd_files() {
  local exe
  local -a in=()
  if [[ ${1:-} == inside && ! -e inside ]]; then in=(--inside); shift; fi          # what opening an archive elsewhere runs
  if [[ ${1:-} == integrate && ! -e integrate ]]; then
    [[ $OSTYPE == linux* ]] || die 1 "files integrate is Linux's"
    "$REPO/control/desktop/files.sh" "${2:-status}"
    return
  fi
  if [[ $OSTYPE == msys* || $OSTYPE == cygwin* ]]; then
    exe=$REPO/control/build/windows/dist/barch-files.exe
    [[ -x $exe ]] || die 1 "BArch Files is not built: control\\build-windows.bat"
    "$exe" "${in[@]}" ${1:+"$1"} >/dev/null 2>&1 &
    disown
    return
  fi
  exe=$REPO/control/build/linux/barch-files
  [[ -x $exe ]] || die 1 "BArch Files is not built: barch control build"
  setsid -f uwsm app -- "$exe" "${in[@]}" ${1:+"$1"} >/dev/null 2>&1
}

# view [file] · shot [region|window|screen|pin [seconds] | file] · notes [new|title|file] · disks [disk|image] · monitor [by]:
# the small programs of control/ (Linux). One already open takes what is asked.
cmd_own() {
  local exe=$REPO/control/build/linux/barch-$1
  [[ $OSTYPE == linux* ]] || die 1 "barch $1 is Linux's"
  [[ -x $exe ]] || die 1 "it is not built: barch control build"
  shift
  setsid -f uwsm app -- "$exe" "$@" >/dev/null 2>&1
}

# clip [file] · clip info <file> · clip export <file> [edit...]: the video editor (quickshell/clip) and
# its ffmpeg side (clip.py, shared with the window). A running window gets the file over IPC.
CLIP_PY=$HOME/.config/quickshell/clip/clip.py
cmd_clip() {
  local sub=${1:-} file
  case $sub in
    info)
      [[ -n ${2:-} ]] || usage_error "clip info <file>"
      need python3
      show "$(python3 "$CLIP_PY" probe "$2")" '"\(.width)×\(.height) · \(.fps) fps · \(.codec)" + (if .bits > 8 then " \(.bits)-bit" else "" end) + (if .hdr then " · HDR" else "" end) + " · \(.duration | floor / 60 | floor):\(.duration | floor % 60 | tostring | if length < 2 then "0" + . else . end) · " + (if .audio then "\(.audio.codec) \(.audio.channels)ch" else "no audio" end) + (if .rotation != 0 then " · rotated \(.rotation)°" else "" end)' ;;
    export)
      shift
      need python3
      need ffmpeg
      if [[ $JSON == 1 ]]; then
        local out rc=0
        out=$(python3 "$CLIP_PY" export "$@" --json) || rc=$?
        jq . <<<"$(tail -1 <<<"$out")"
        return $rc
      fi
      python3 "$CLIP_PY" export "$@" ;;
    -*) usage_error "clip [<file>] · clip info <file> · clip export <file> [edit...]" ;;
    *)
      file=${1:-}
      if [[ -n $file ]]; then
        [[ -r $file ]] || die 1 "cannot read '$file'"
        file=$(readlink -f "$file")
      fi
      local cfg=$HOME/.config/quickshell/clip
      if qs -p "$cfg" ipc show >/dev/null 2>&1; then
        qs -p "$cfg" ipc call app open "$file" >/dev/null
      else
        env "BARCH_CLIP_FILE=$file" setsid -f uwsm app -- qs -p "$cfg" >/dev/null 2>&1
      fi ;;
  esac
}

# whatsapp [show|hide|toggle|status|quit|<link>]: WhatsApp Web in the tray (barch-whatsapp.service, whatsapp.py)
cmd_whatsapp() {
  local sub=${1:-show} name=org.barch.WhatsApp out i url=""
  case $sub in
    show | hide | toggle | status | quit) ;;
    whatsapp:* | https://*) url=$sub ;;
    *) usage_error "whatsapp [show|hide|toggle|status|quit|<link to a conversation>]" ;;
  esac
  if ! busctl --user status "$name" >/dev/null 2>&1; then
    case $sub in
      status) show '{"ok":true,"running":false}' '"not running (barch whatsapp opens it)"'; return ;;
      hide | quit) return 0 ;;
    esac
    # --no-block: with the keyring still locked the unit waits for it (keyring-wait)
    systemctl --user start --no-block barch-whatsapp.service || die 1 "barch-whatsapp.service did not start"
    for ((i = 0; i < 50; i++)); do
      busctl --user status "$name" >/dev/null 2>&1 && break
      sleep 0.1
    done
    sub=show
  fi
  if [[ $url ]]; then
    busctl --user call "$name" /StatusNotifierItem "$name" Open s "$url" >/dev/null || die 1 "barch-whatsapp did not answer: journalctl --user -u barch-whatsapp"
    return
  fi
  out=$(busctl --user --json=short call "$name" /StatusNotifierItem "$name" "${sub^}") \
    || die 1 "barch-whatsapp did not answer: journalctl --user -u barch-whatsapp"
  [[ $sub != status ]] || show "$(jq -r '.data[0]' <<<"$out")" \
    '(if .window then (if .hidden then "in the tray" else "on screen" end) else "opening" end) + " · \(.unread) new messages"'
}
