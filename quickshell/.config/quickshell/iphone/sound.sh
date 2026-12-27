#!/usr/bin/env bash
# One phone's sound on this machine's default output, only while it is asked for:
#   sound.sh choose <address> <name>    that phone, instead of the one before (starts barch-iphone-sound.service)
#   sound.sh release [<address>]        nobody (only if it was that one)
#   sound.sh                            what the service runs
# The choice lives in the runtime folder, so a login never starts with one. WirePlumber never links what a phone sends
# (51-bluez.conf: iOS opens the stream by itself now and then), so a loopback of our own does, for the chosen one alone:
# it follows the default output and has its own volume in the mixer, under the phone's name.
set -uo pipefail
file=${XDG_RUNTIME_DIR:?}/barch-phone-sound        # address, then name
unit=barch-iphone-sound.service

case ${1:-} in
  choose)
    [[ ${2:-} =~ ^([0-9A-F]{2}:){5}[0-9A-F]{2}$ ]] || exit 2
    # the name goes into PipeWire's properties: only what cannot end a string there
    printf '%s\n%s\n' "$2" "$(tr -d '"\\\n{}' <<<"${3:-Phone}")" >"$file.new" && mv "$file.new" "$file"
    exec systemctl --user restart "$unit" ;;
  release)
    if [[ -n ${2:-} && -f $file && $(head -1 "$file") != "$2" ]]; then exit 0; fi
    rm -f "$file"
    exec systemctl --user stop "$unit" ;;
esac

[[ -f $file ]] || exit 0
{ read -r address; read -r name; } <"$file"
pw-loopback -n barch-iphone -c 2 -m '[ FL FR ]' \
  --capture-props='{ node.name = barch-iphone-in, node.autoconnect = false, stream.dont-remix = true }' \
  --playback-props="{ node.name = barch-iphone, node.description = \"$name\", media.name = \"$name\", application.name = \"$name\", application.icon-name = phone }" &
loop=$!
trap 'kill "$loop" 2>/dev/null' EXIT
trap 'exit 0' TERM INT

# the phone's node comes and goes (its name ends in a number that changes); a link that is already there is refused, quietly
while kill -0 "$loop" 2>/dev/null; do
  while read -r port; do
    pw-link "$port" "barch-iphone-in:input_${port##*_}" 2>/dev/null
  done < <(pw-link -o 2>/dev/null | grep -E "^bluez_input\\.${address//:/_}(\\..*)?:output_F[LR]\$")
  sleep 1 & wait $!
done
