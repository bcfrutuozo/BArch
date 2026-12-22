# shellcheck shell=bash
# barch: apps with their own window: System Center, Packages, Mixer, Clip, WhatsApp.
# Sourced by bin/.local/bin/barch, which defines the globals ($PROG, $JSON, $REPO, $STATE, $BARCH).

cmd_center() { app_open center BARCH_CENTER_PAGE "${1:-}"; }
cmd_packages() { app_open packages BARCH_PACKAGES_PAGE "${1:-}"; }
cmd_mixer() { app_open mixer BARCH_MIXER_PAGE "${1:-}"; }

# control [page] · control build · control sync: BArch Control (control/, C++), built in place
cmd_control() {
  local exe=$REPO/control/build/linux/barch-control
  if [[ ${1:-} == build ]]; then bash "$REPO/control/build-linux.sh"; return; fi
  if [[ ${1:-} == sync ]]; then "$REPO/control/build/linux/barch-lightsd" --sync; return; fi
  [[ -x $exe ]] || die 1 "BArch Control is not built: barch control build"
  setsid -f uwsm app -- "$exe" ${1:+--page "$1"} >/dev/null 2>&1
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

# whatsapp [show|hide|toggle|status|quit]: WhatsApp Web in the tray (barch-whatsapp.service, whatsapp.py)
cmd_whatsapp() {
  local sub=${1:-show} name=org.barch.WhatsApp out i
  case $sub in
    show | hide | toggle | status | quit) ;;
    *) usage_error "whatsapp [show|hide|toggle|status|quit]" ;;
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
  out=$(busctl --user --json=short call "$name" /StatusNotifierItem "$name" "${sub^}") \
    || die 1 "barch-whatsapp did not answer: journalctl --user -u barch-whatsapp"
  [[ $sub != status ]] || show "$(jq -r '.data[0]' <<<"$out")" \
    '(if .window then (if .hidden then "in the tray" else "on screen" end) else "opening" end) + " · \(.unread) new messages"'
}
