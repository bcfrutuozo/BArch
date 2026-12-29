#!/usr/bin/env bash
# Installs (or updates) Frigate on the NAS, over ssh (the `nas` host of ~/.ssh/config):
#
#   links      ~/.config/barch/frigate-cameras.txt -> appdata/frigate/cameras.env   (600; never printed, never in the repo)
#   settings   deploy/config.base.yml + the cameras -> appdata/frigate/config.yml    (only when missing, or with --force)
#   template   deploy/frigate.xml -> Unraid's own templates, so its Docker page can edit the container
#
# The settings are tried with Frigate's own check before the container is made. The recordings are never touched.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
NAS=${NAS:-nas}
links=${BARCH_CAMERAS:-$HOME/.config/barch/frigate-cameras.txt}
image=$(sed -n 's:.*<Repository>\(.*\)</Repository>.*:\1:p' "$here/deploy/frigate.xml")
app=/mnt/user/appdata/frigate
force=0
case "${1:-}" in
  "") ;;
  --force) force=1 ;;
  *) echo "usage: install.sh [--force]" >&2; exit 2 ;;
esac
on_nas() { ssh -o BatchMode=yes "$NAS" "$@"; }

[ -f "$links" ] || { echo "install: no $links (README.md says what goes in it)" >&2; exit 1; }
env=$(python3 "$here/cameras.py" env "$links")
config=$(cat "$here/deploy/config.base.yml"; python3 "$here/cameras.py" config "$links")

on_nas "mkdir -p $app /mnt/user/nvr/Frigate && umask 077 && cat > $app/cameras.env" <<< "$env"
if ((force)) || ! on_nas "[ -s $app/config.yml ]"; then
  on_nas "[ ! -s $app/config.yml ] || cp $app/config.yml $app/config.yml.before; cat > $app/config.yml" <<< "$config"
  echo "frigate: config.yml written, $(grep -c . <<< "$env") cameras"
else
  echo "frigate: config.yml left as it is (--force writes it again, the old one kept as config.yml.before)"
fi
on_nas "cat > /boot/config/plugins/dockerMan/templates-user/my-frigate.xml" < "$here/deploy/frigate.xml"

on_nas "docker pull -q $image > /dev/null && t=\$(mktemp -d) && cp $app/config.yml \$t/ && { docker run --rm --env-file $app/cameras.env -v \$t:/config --entrypoint python3 $image -u -m frigate --validate-config; r=\$?; rm -rf \$t; exit \$r; }" 2>&1 \
  | sed -E 's#(rtsps?x?://)[^ "]*#\1...#g' | tail -15

on_nas bash -s <<EOF
set -e
docker network inspect frigate > /dev/null 2>&1 || docker network create frigate > /dev/null
docker rm -f frigate > /dev/null 2>&1 || true
docker run -d --name frigate --restart unless-stopped --network frigate \\
  --shm-size=256m --tmpfs /tmp/cache:size=1g --stop-timeout=30 --env-file=$app/cameras.env -e TZ=America/Sao_Paulo \\
  --device /dev/dri/renderD129:/dev/dri/renderD128 -p 8971:8971 \\
  -v $app:/config -v /mnt/user/nvr/Frigate:/media/frigate -v /etc/localtime:/etc/localtime:ro \\
  -l net.unraid.docker.managed=dockerman -l 'net.unraid.docker.webui=https://[IP]:[PORT:8971]/' $image > /dev/null
EOF
echo "frigate: running, https://<the NAS>:8971"
echo "The first password of admin is in its log, once: ssh $NAS docker logs frigate 2>&1 | grep -A3 -i password"
