#!/usr/bin/env bash
# Installs (or updates) the collector on the NAS over the appdata share:
#
#   app        -> appdata/barch-collector/app/barch_collector  (replaced on every run, tests first)
#   samplers   -> appdata/barch-collector/app/agent            (agent/nas.py, agent/pfsense.py, agent/certs)
#   settings   -> appdata/barch-collector/config.json          (only when missing)
#   token      -> appdata/barch-collector/secrets.json         (only when missing: a fresh one)
#   NAS key    -> appdata/barch-collector/nas.json             (only when missing: ~/.config/barch/nas.json)
#   firewalls  -> appdata/barch-collector/pfsense.json         (only with --firewalls: ~/.config/barch/pfsense.json)
#   s6 scripts -> staged in the temporary share when they change; root installs them
#
# The database (appdata/barch-collector/data/collector.db) is never touched from here. Nothing runs on
# the server by itself: the steps that need root or the Unraid UI are printed at the end.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
APPDATA=${APPDATA:-/mnt/nasfrutuozo/appdata}
NAS_URL=${NAS_URL:-http://100.100.0.10:8341}
conf_dir=$HOME/.config/barch
conf=$conf_dir/collector.json
firewalls=0
case "${1:-}" in
  "") ;;
  --firewalls) firewalls=1 ;;
  *) echo "usage: install.sh [--firewalls]" >&2; exit 2 ;;
esac

[ -d "$APPDATA" ] || { echo "install: $APPDATA not found (is the appdata share mounted?)" >&2; exit 1; }

dst=$APPDATA/barch-collector
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s "$here/tests" -q 2>&1 | tail -1
mkdir -p "$dst/app"
stamp=$(date +%Y%m%d%H%M%S)
rm -rf "$dst/app/barch_collector.new" "$dst/app/agent.new"
cp -r "$here/barch_collector" "$dst/app/barch_collector.new"
mkdir -p "$dst/app/agent.new"
cp "$repo/agent/nas.py" "$repo/agent/pfsense.py" "$dst/app/agent.new/"
cp -r "$repo/agent/certs" "$dst/app/agent.new/"
find "$dst/app/barch_collector.new" -name __pycache__ -prune -exec rm -rf {} +
for d in barch_collector agent; do
  [ -d "$dst/app/$d" ] && mv "$dst/app/$d" "$dst/app/.old-$d-$stamp"
  mv "$dst/app/$d.new" "$dst/app/$d"
done
for old in "$dst/app"/.old-*; do
  [ -e "$old" ] && { rm -rf "$old" 2>/dev/null || echo "note: $old could not be removed from here (container files); harmless"; }
done
echo "collector: app copied to $dst/app"

[ -f "$dst/config.json" ] || { cp "$here/deploy/config.example.json" "$dst/config.json"; echo "collector: config.json created"; }
if [ ! -f "$dst/secrets.json" ]; then
  token=$(python3 -c 'import secrets; print(secrets.token_urlsafe(32))')
  (umask 077; jq -n --arg t "$token" '{token: $t}' > "$dst/secrets.json")
  echo "collector: secrets.json created"
fi
if [ ! -f "$dst/nas.json" ]; then
  if [ -f "$conf_dir/nas.json" ]; then
    (umask 077; cat "$conf_dir/nas.json" > "$dst/nas.json")
    echo "collector: nas.json copied"
  else
    echo "collector: no $conf_dir/nas.json (barch nas setup): the NAS is not sampled"
  fi
fi
if ((firewalls)); then
  if [ ! -f "$conf_dir/pfsense.json" ]; then
    echo "collector: no $conf_dir/pfsense.json (barch fw setup)" >&2
  elif (umask 077; cat "$conf_dir/pfsense.json" > "$dst/pfsense.json") 2>/dev/null; then
    echo "collector: pfsense.json copied"
  else
    echo "collector: pfsense.json belongs to the container: replace it as root" >&2
  fi
fi

token=$(jq -r '.token // ""' "$dst/secrets.json" 2>/dev/null || true)
mkdir -p "$conf_dir"
if [ -n "$token" ]; then
  (umask 077; jq -n --arg u "$NAS_URL" --arg t "$token" '{url: $u, token: $t}' > "$conf")
  echo "collector: $conf knows the API (the other system needs the same file)"
else
  token=$(jq -r '.token // ""' "$conf" 2>/dev/null || true)
  echo "collector: secrets.json is not readable from here (owned by the container user): $conf left as it is"
fi

# the service reloads only when it restarts: ask it to (s6 brings it back with the new code)
if [ -n "$token" ] && curl -sf --max-time 10 -X POST -H "X-Barch-Token: $token" "$NAS_URL/api/restart" >/dev/null 2>&1; then
  echo "collector: restarted with the new code"
else
  echo "collector: not running yet: see the container steps below"
fi

stage_smb=${STAGE:-/mnt/nasfrutuozo/temporary/barch-collector-s6}
stage_srv=/mnt/user/temporary/barch-collector-s6
seen="$HOME/.cache/barch/collector-s6.sha"
sum=$(cd "$here/deploy" && sha256sum custom-cont-init.d/* custom-services.d/* | sha256sum | cut -c1-16)
if [ "$(cat "$seen" 2>/dev/null)" != "$sum" ]; then
  mkdir -p "$stage_smb"
  cp -r "$here/deploy/custom-cont-init.d" "$here/deploy/custom-services.d" "$stage_smb/"
  echo
  echo "the s6 scripts changed: on Unraid, as root, then docker restart barch-collector:"
  for f in custom-cont-init.d/50-collector-packages custom-services.d/collector; do
    echo "  install -D -m 755 -o root -g root $stage_srv/$f /mnt/user/appdata/barch-collector-init/$f"
  done
  echo "  rm -rf $stage_srv"
  mkdir -p "$(dirname "$seen")" && echo "$sum" > "$seen"
else
  echo "collector: s6 scripts unchanged since the last install"
fi

cat <<'EOT'

Unraid, once:
  barch-collector (Docker > Add Container):
    Repository  ghcr.io/linuxserver/baseimage-alpine:3.23-0eccc513-ls2
    Network     frutuozoproxy
    Variables   PUID=99  PGID=100  TZ=America/Sao_Paulo
    Port        8341 -> 8341                                 (TCP; LAN only, never through the reverse proxy)
    Path  /mnt/user/appdata/barch-collector                          -> /config
    Path  /mnt/user/appdata/barch-collector-init/custom-cont-init.d -> /custom-cont-init.d   (read only)
    Path  /mnt/user/appdata/barch-collector-init/custom-services.d  -> /custom-services.d    (read only)
  then: chown -R 99:100 /mnt/user/appdata/barch-collector && chmod -R u=rwX,g=rwX,o=rX /mnt/user/appdata/barch-collector
        chmod o+w /mnt/user/appdata/barch-collector && chmod -R o+w /mnt/user/appdata/barch-collector/app   (this desktop updates it)
        chmod 600 /mnt/user/appdata/barch-collector/{secrets,nas,pfsense}.json 2>/dev/null
  log: docker logs -f barch-collector | grep -i collector

The firewalls are asked only after install.sh --firewalls. First let the NAS's address into each pfSense's REST
API access list: a refused call counts towards the login protection, and it is the NAS that would be banned.
EOT
