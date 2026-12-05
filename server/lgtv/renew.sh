#!/bin/bash
# Keeps the LG TV's Developer Mode alive (and with it the Homebrew Channel and YouTube AdFree).
# Runs daily on the NAS as an Unraid User Script; install.sh puts it there.
#
# LG ends a Developer Mode session after ~1000 hours unless it is extended, and the apps installed
# through it disappear with it. Each run reads the current session token from the TV over its
# developer SSH (so a re-enabled Developer Mode with a new token is picked up), keeps the last one
# it read for when the TV is off, and asks LG to reset the session's timer. An Unraid notification
# goes out only when something needs a person: the renewal failed or little time is left.
#
# Everything lives on the flash (survives reboots, mode 600 there):
#   /boot/config/barch/lgtv/host         the TV's address
#   /boot/config/barch/lgtv/key          its developer SSH key, without a passphrase
#   /boot/config/barch/lgtv/token        last token read from the TV (secret)
#   /boot/config/barch/lgtv/known_hosts  the TV's host key
set -uo pipefail

dir=/boot/config/barch/lgtv
api=https://developer.lge.com/secure
notify=/usr/local/emhttp/webGui/scripts/notify
warn_hours=240   # notify when less than this is left after a renewal

alert() {  # alert <importance> <message>
  echo "lgtv: $2"
  [ -x "$notify" ] && "$notify" -e "LG TV Developer Mode" -s "LG TV Developer Mode" -d "$2" -i "$1"
}

host=$(cat "$dir/host" 2>/dev/null) || { alert alert "no $dir/host: run install.sh again"; exit 1; }

token=$(ssh -i "$dir/key" -p 9922 -o BatchMode=yes -o ConnectTimeout=10 \
  -o UserKnownHostsFile="$dir/known_hosts" -o StrictHostKeyChecking=accept-new \
  -o HostKeyAlgorithms=+ssh-rsa -o PubkeyAcceptedAlgorithms=+ssh-rsa \
  "prisoner@$host" 'cat /var/luna/preferences/devmode_enabled' 2>/dev/null | tr -d '[:space:]')
if [[ "$token" =~ ^[0-9A-Za-z]{32,128}$ ]]; then
  [ "$token" = "$(cat "$dir/token" 2>/dev/null)" ] || { printf '%s\n' "$token" > "$dir/token"; echo "lgtv: token updated from the TV"; }
else
  token=$(cat "$dir/token" 2>/dev/null)
  [ -n "$token" ] || { alert alert "the TV ($host) did not answer and no token was saved yet"; exit 1; }
  echo "lgtv: TV not reachable, using the saved token"
fi

reset=$(curl -fsS --max-time 30 "$api/ResetDevModeSession.dev?sessionToken=$token") || {
  alert warning "LG's server did not answer; will retry tomorrow"; exit 1; }
if [ "$(jq -r .result <<<"$reset" 2>/dev/null)" != success ]; then
  alert alert "LG refused the renewal ($(jq -r .errorMsg <<<"$reset" 2>/dev/null)). Developer Mode may have ended: open the Developer Mode app on the TV, then run this script again."
  exit 1
fi

left=$(curl -fsS --max-time 30 "$api/CheckDevModeSession.dev?sessionToken=$token" | jq -r .errorMsg 2>/dev/null)
hours=${left%%:*}
echo "lgtv: renewed, ${left:-?} left"
if [[ "$hours" =~ ^[0-9]+$ ]] && [ "$hours" -lt "$warn_hours" ]; then
  alert warning "renewed, but only $left left on the TV's Developer Mode"
fi
