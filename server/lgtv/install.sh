#!/usr/bin/env bash
# Installs (or updates) renew.sh on the NAS as the daily User Script "LG TV Developer Mode".
#
#   install.sh <tv-address> <key>   first time: the TV's address and its developer SSH key
#                                   (webos_rsa from the Developer Mode app's key server, already
#                                   decrypted: ssh-keygen -p -P <passphrase> -N "" -f <copy>)
#   install.sh                      later: only the script is copied again
#
# Runs it once at the end, so the output shows whether the TV and LG answered.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
NAS=${NAS:-nas}
ssh_nas() { ssh -o ControlMaster=no -o ControlPath=none "$NAS" "$@"; }

name="LG TV Developer Mode"
scripts=/boot/config/plugins/user.scripts
conf=/boot/config/barch/lgtv

case $# in
  0) ;;
  2) [ -f "$2" ] || { echo "install: no key file $2" >&2; exit 1; }
     ssh_nas "mkdir -p '$conf' && printf '%s\n' '$1' > '$conf/host' && cat > '$conf/key'" < "$2"
     echo "lgtv: TV address and key copied to $conf" ;;
  *) echo "usage: install.sh [<tv-address> <key>]" >&2; exit 2 ;;
esac

ssh_nas "[ -s '$conf/host' ] && [ -s '$conf/key' ]" || { echo "install: run it once with <tv-address> <key>" >&2; exit 1; }
ssh_nas "[ -d '$scripts' ]" || { echo "install: the User Scripts plugin is not installed on the NAS" >&2; exit 1; }

ssh_nas "mkdir -p '$scripts/scripts/$name' && cat > '$scripts/scripts/$name/script'" < "$here/renew.sh"
ssh_nas "printf '%s\n' 'Keeps the LG TV Developer Mode (Homebrew Channel, YouTube AdFree) alive; BArch server/lgtv' > '$scripts/scripts/$name/description'"

# Daily schedule, merged into the plugin's schedule.json (what its page writes); /etc/cron.daily reads
# that file on every run, so nothing else needs regenerating.
path="$scripts/scripts/$name/script"
ssh_nas "f='$scripts/schedule.json'; [ -s \"\$f\" ] || echo '{}' > \"\$f\"
  jq --arg p '$path' '.[\$p] = {script: \$p, frequency: \"daily\", id: \"scheduleLGTVDeveloperMode\", custom: \"\"}' \"\$f\" > \"\$f.new\" && mv \"\$f.new\" \"\$f\""
echo "lgtv: User Script \"$name\" installed, daily"

ssh_nas "bash '$path'"
