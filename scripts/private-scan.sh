#!/usr/bin/env bash
# Refuses a commit that would publish something private: every line of the staged tree is matched
# against the extended regexes in ~/.config/barch/private.txt (one per line, # comments), which
# stays on this machine (your domain, a public address, a hostname). Run by sync.sh after `git add`.
#   ./scripts/private-scan.sh            # exit 1 and the hits when something matches
set -euo pipefail
source "$(dirname "$0")/lib.sh"

list=${BARCH_PRIVATE:-$HOME/.config/barch/private.txt}
step "Private patterns"
if [[ ! -s $list ]]; then
  # a Windows install starts without it, and the repo is public: no commit from there until it is copied over
  ((BARCH_WINDOWS)) && die "$list is missing or empty: copy it from Linux (or restore it from the backup) before committing from Windows."
  warn "$list is missing or empty: nothing private is checked (one regex per line, e.g. example\\.com)"
  exit 0
fi
cd "$REPO"
patterns=$(tr -d '\r' < "$list" | grep -vE '^[[:space:]]*(#|$)' || true)
[[ -n $patterns ]] || { ok "No patterns in $list."; exit 0; }
# a real file (git on Windows cannot open /dev/fd), and only git's 1 means clean: a scan that could not
# run must not pass for one that found nothing
tmp=$(mktemp)
trap 'rm -f "$tmp"' EXIT
printf '%s\n' "$patterns" > "$tmp"
rc=0
hits=$(git grep --cached -n -I -i -E -f "$tmp") || rc=$?
case $rc in
  0)
    printf '%s\n' "$hits" | cut -c1-200 >&2
    die "$(wc -l <<<"$hits") line(s) above match $list: move them to a config outside the repo." ;;
  1) ok "Nothing private staged." ;;
  *) die "the scan itself failed (git grep exit $rc): nothing was checked." ;;
esac
