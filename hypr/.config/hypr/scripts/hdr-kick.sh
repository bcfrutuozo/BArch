#!/usr/bin/env bash
# Kicks the AW back into HDR after DPMS or a resume: 120 Hz, then its own config again.
# The mode comes from BArch.monitors (monitors.lua) plus the bar's overrides (HDR, SDR
# brightness), so the kick never undoes what the Control Center set.
#
# If nvidia-drm has refused a modeset since the screen came back ("Failed to apply atomic
# modeset" after a bad resume), it stops: more modesets on a GPU in that state hung the
# whole machine (2026-10-28).
#
# After the kick it checks the refresh rate the monitor really got. After a resume the
# driver can silently refuse every mode above 60 Hz (the atomic test commit fails with
# EINVAL, the 10-bit swapchain cannot be allocated) and Hyprland falls back to 60 Hz
# without the kernel logging anything, so the old check saw nothing (2026-10-29). What
# brings the link back is a fresh negotiation: disable the output and enable it again
# with its config. If even that leaves it low, it says so in a notification.
#
# hypridle calls it twice for one resume (after_sleep_cmd and the on-resume of the dpms
# listener). The second call reconnected the output again right after the first had
# given up, the AW vanished from `hyprctl monitors` and the empty rate read as success
# (2026-11-02). So the runs are serialized, a call within 30 s of the last one's start is
# dropped, and a monitor missing after the reconnect counts as a failure.
#
# Suspend: restoring the AW's 240 Hz link at resume fails (EINVAL on the restore, no 10-bit
# buffer, 60 Hz) and even a reconnect left it black until the monitor replugged itself
# (2026-11-02 14:31). So `sleep` (hypridle before_sleep_cmd) turns the output off before the
# machine sleeps, and `resume` (after_sleep_cmd) waits until the GPU and the side monitor are
# back and only then turns the AW on, as if it had been plugged in later: a fresh connect.
#
# Hyprland applies hl.monitor only when it draws its next frame, and with the screens already off
# (10 min before the suspend) there is none: the "off" stayed pending until the wake, where turning every
# screen on lit the AW, then switched it off, then on again (2026-12-26). So nothing else may turn
# the AW on after a suspend: `resume` wakes the side monitor alone, whose first frame carries out
# the pending "off" with the AW still dark, and only then turns the AW on, once. `wake` (the dpms
# listener's on-resume) turns every screen on, unless a suspend is in between: `resume` owns that.
#
# HDR signal: after that fresh connect Hyprland sends PQ in BT.2020 but not the metadata that tells
# the monitor so (HDR_OUTPUT_METADATA empty, kernel "Infoframe changed ... hdr=0"), and the AW shows
# it as SDR: a washed out picture until it was power cycled, while `hyprctl monitors` says "hdr"
# (2026-12-26). So every run ends by reading what the GPU really sends (`hdr_signal`) and, when the
# metadata is missing, goes to SDR and back, which makes Hyprland send it.
MON="DP-1"
SIDE="HDMI-A-2"
METHOD="${1:-modeset}"   # modeset | dpms | sleep | resume | wake

RUNDIR="${XDG_RUNTIME_DIR:-/tmp}"
SLEPT="$RUNDIR/barch-hdr-kick.slept"   # the AW was turned off for a suspend

if [ "$METHOD" = "sleep" ]; then
  touch "$SLEPT"
  hyprctl eval "hl.monitor({ output = '$MON', disabled = true })" >/dev/null
  logger -t hdr-kick "$MON to be off for the suspend (at the next frame: at the wake, if the screens are off)"
  exit 0
fi

exec 9>"$RUNDIR/barch-hdr-kick.lock"
flock 9
if [ -f "$SLEPT" ] && [ "$METHOD" != "resume" ]; then
  # the dpms listener's on-resume also fires after a suspend: the resume run owns the AW
  logger -t hdr-kick "$MON is off for the suspend; leaving it to the resume run"
  exit 0
fi

screen_on() {  # $1 = output; none = all of them
  hyprctl dispatch "hl.dsp.dpms({ action = \"on\"${1:+, monitor = \"$1\"} })" >/dev/null
}

if [ "$METHOD" = "wake" ] || { [ "$METHOD" = "resume" ] && [ ! -f "$SLEPT" ]; }; then
  screen_on
fi
STAMP="$RUNDIR/barch-hdr-kick.last"
now=$(date +%s)
if [ "$METHOD" != "resume" ] && [ -f "$STAMP" ] && [ $((now - $(cat "$STAMP" 2>/dev/null || echo 0))) -lt 30 ]; then
  logger -t hdr-kick "another kick ran less than 30 s ago; skipping"
  exit 0
fi
echo "$now" >"$STAMP"

# Turning the AW off and on while the session is locked destroys its lock surface and the lock
# process makes a new one, but Hyprland hands the keyboard to a lock surface only when the
# pointer moves or clicks on it: the password field ignored typing until a click (2026-11-09).
# Warping the cursor to the AW's center is that pointer event. Only while locked, so an unlocked
# desktop keeps its pointer and focus.
focus_lock() {
  qs -p "$HOME/.config/quickshell/lock" ipc call lock state 2>/dev/null | grep -q '"locked":true' || return 0
  sleep 0.5   # let the new surface map
  local c
  c=$(hyprctl -j monitors 2>/dev/null | jq -r --arg m "$MON" '.[] | select(.name == $m) |
      if (.transform % 2) == 1 then [.height, .width] else [.width, .height] end as $s |
      "\((.x + $s[0] / .scale / 2) | floor) \((.y + $s[1] / .scale / 2) | floor)"')
  [ -n "$c" ] || return 0
  hyprctl dispatch "hl.dsp.cursor.move({ x = ${c% *}, y = ${c#* } })" >/dev/null
  logger -t hdr-kick "session locked: pointer moved to $MON so its lock surface gets the keyboard"
}
trap focus_lock EXIT

SINCE=$(date -d '-15 seconds' '+%Y-%m-%d %H:%M:%S')

drm_failed() {
  journalctl -k -q --no-pager -o cat --since "$SINCE" 2>/dev/null |
    grep -q 'Failed to apply atomic modeset'
}

# HDMI 2.1 link training failed when the AW woke up: the driver fell back to TMDS (60 Hz at
# 4K) and only a fresh link (reconnect) brings FRL back; the 120 Hz kick cannot (2026-11-02,
# every dpms wake of the day)
frl_failed() {
  journalctl -k -q --no-pager -o cat --since "$SINCE" 2>/dev/null |
    grep -q 'HDMI FRL link training failed'
}

give_up() {
  logger -t hdr-kick "nvidia-drm refused a modeset on $MON ($1); skipping the HDR kick"
  barch notify "Display" "The GPU refused a modeset after the screen came back; HDR kick skipped." \
    --critical --app "hdr-kick" >/dev/null 2>&1
  exit 1
}

aw() {  # $1 = a value to apply over the monitor's config, $2 = its key (mode); no $1 = the config itself
  if [ -n "$1" ]; then
    hyprctl eval "local t = BArch.monitor_config('$MON')
      t.disabled = false
      t.${2:-mode} = '$1'
      hl.monitor(t)"
  else
    hyprctl eval "BArch.apply_monitor('$MON')"
  fi
}

# refresh rate the monitor is really running at, rounded (240.00000 -> 240)
refresh_now() {
  hyprctl -j monitors 2>/dev/null | jq -r --arg m "$MON" '.[] | select(.name == $m) | .refreshRate | round'
}

# refresh rate the config asks for ("3840x2160@240" -> 240). `hyprctl eval` prints nothing
# but errors, so the value comes back inside one; empty if the mode has no rate.
refresh_wanted() {
  hyprctl eval "error('WANT=' .. tostring(BArch.monitors['$MON'].mode))" 2>&1 |
    grep -o 'WANT=[^ ]*' | grep -o '@[0-9]*' | tr -d @
}

# a fresh link: off, then on again with the full config (apply_monitor sets disabled = false)
reconnect() {
  logger -t hdr-kick "$MON came back at $(refresh_now) Hz instead of $1; reconnecting the output"
  hyprctl eval "hl.monitor({ output = '$MON', disabled = true })" >/dev/null
  sleep 1.5
  aw "" >/dev/null
  wait_rate "$1"
}

# poll until the AW runs at $1 Hz (up to $2 half-seconds, 16 = 8 s); returns as soon as it does
wait_rate() {
  local r
  for _ in $(seq "${2:-16}"); do
    sleep 0.5
    r=$(refresh_now)
    [ -n "$r" ] && [ "$r" -ge "$1" ] && return 0
  done
  return 1
}

# the HDR metadata the GPU is sending to the AW: "yes", "no", or nothing when it cannot be read
hdr_sent() {
  local id
  id=$(cat /sys/class/drm/card*-"$MON"/connector_id 2>/dev/null | head -n 1)
  [ -n "$id" ] || return 0
  drm_info -j 2>/dev/null | jq -r --argjson id "$id" '[.. | objects | select(has("connectors")) | .connectors[]
      | select(.id == $id) | .properties.HDR_OUTPUT_METADATA | select(. != null)
      | if (.data.eotf // 0) == 2 then "yes" else "no" end][0] // empty'
}

# poll while the metadata is missing (it goes with the first frames), 3 s at most; true = not missing
hdr_ok() {
  for _ in $(seq 6); do
    [ "$(hdr_sent)" = "no" ] || return 0
    sleep 0.5
  done
  return 1
}

# HDR on in the config but no metadata on the wire: SDR and back
hdr_signal() {
  hyprctl eval "error('CM=' .. tostring(BArch.monitor_config('$MON').cm))" 2>&1 | grep -q 'CM=hdr' || return 0
  hdr_ok && return 0
  drm_failed && give_up "before sending the HDR metadata again"
  logger -t hdr-kick "$MON is in HDR but gets no HDR metadata (washed out); SDR and back"
  aw srgb cm >/dev/null
  sleep 2
  aw "" >/dev/null
  sleep 1
  if hdr_ok; then
    logger -t hdr-kick "$MON gets its HDR metadata again"
  else
    logger -t hdr-kick "$MON still gets no HDR metadata"
    barch notify "Display" "The main monitor came back without its HDR signal (washed out). Turn it off and on." \
      --critical --app "hdr-kick" >/dev/null 2>&1
  fi
}

listed() {  # $1 = output: enabled in Hyprland, whether its screen is on or not
  hyprctl -j monitors 2>/dev/null | jq -e --arg m "$1" 'any(.[]; .name == $m)' >/dev/null
}

dpms_on() {  # $1 = output: present in `hyprctl monitors` with dpms on
  hyprctl monitors | grep -A25 "Monitor $1" | grep -q "dpmsStatus: 1"
}

if [ "$METHOD" = "resume" ] && [ -f "$SLEPT" ]; then
  # the side monitor alone: its first frame switches the AW off for real. Up to 6 s, also when there is
  # no side monitor (then nothing is pending any more once the AW gets its config below)
  screen_on "$SIDE"
  for _ in $(seq 12); do dpms_on "$SIDE" && ! listed "$MON" && break; sleep 0.5; done
  listed "$MON" && logger -t hdr-kick "$MON was not switched off before being turned on"
  sleep 2   # a moment more, so the AW is connected on a driver that has finished restoring
  rm -f "$SLEPT"
  drm_failed && give_up "before turning $MON on after the suspend"
  logger -t hdr-kick "resumed; turning $MON on"
  aw "" >/dev/null
  want=$(refresh_wanted)
  wait_rate "${want:-60}"
  dpms_on "$MON" || screen_on   # connected, but still marked as off
else
  # espera o AW voltar (até ~10s)
  for _ in $(seq 20); do dpms_on "$MON" && break; sleep 0.5; done
  sleep 2
fi
drm_failed && give_up "before the kick"
want=$(refresh_wanted)

if [ "$METHOD" = "resume" ]; then
  :   # just connected with its full config: no kick, only the check below
elif frl_failed && [ -n "$want" ]; then
  # straight to the reconnect: the kick below would only be one more modeset on a dead link
  logger -t hdr-kick "HDMI FRL link training failed on wake; reconnecting $MON right away"
  reconnect "$want"
elif [ "$METHOD" = "dpms" ]; then
  hyprctl dispatch "hl.dsp.dpms({ action = \"disable\", monitor = \"$MON\" })"
  sleep 3
  hyprctl dispatch "hl.dsp.dpms({ action = \"enable\", monitor = \"$MON\" })"
else
  aw "3840x2160@120"
  sleep 2
  drm_failed && give_up "at 120 Hz"
  aw ""
fi

[ -n "$want" ] || { hdr_signal; exit 0; }
wait_rate "$want" 4
got=$(refresh_now)
if [ -n "$got" ] && [ "$got" -lt "$want" ]; then
  drm_failed && give_up "before reconnecting"
  reconnect "$want"
  got=$(refresh_now)
  if [ -z "$got" ]; then   # the output did not come back after the reconnect: once more
    logger -t hdr-kick "$MON missing after reconnecting; enabling it again"
    aw "" >/dev/null
    wait_rate "$want"
    got=$(refresh_now)
  fi
  if [ -z "$got" ]; then
    logger -t hdr-kick "$MON did not come back after reconnecting (wanted $want Hz)"
    barch notify "Display" "The main monitor did not come back after reconnecting it. A reboot usually does." \
      --critical --app "hdr-kick" >/dev/null 2>&1
    exit 1
  fi
  if [ "$got" -lt "$want" ]; then
    logger -t hdr-kick "$MON is still at $got Hz after reconnecting (wanted $want)"
    barch notify "Display" "The main monitor came back at $got Hz instead of $want Hz and reconnecting it did not help. A reboot usually does." \
      --critical --app "hdr-kick" >/dev/null 2>&1
    exit 1
  fi
  logger -t hdr-kick "$MON back at $got Hz after reconnecting"
fi
hdr_signal
