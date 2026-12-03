#!/usr/bin/env bash
# Everyday command: check the repo (scripts/check.sh), refresh package lists and system files,
# then commit and push. On Windows (Git Bash) the same, without the package lists and the system files,
# which are this Linux machine's, and never with sudo.
#   ./scripts/sync.sh "message"          # BARCH_NO_CHECK=1 skips the checks
set -euo pipefail
source "$(dirname "$0")/lib.sh"
[[ $EUID -eq 0 ]] && die "Run without sudo: the script asks for it only where needed."

[[ ${BARCH_NO_CHECK:-} == 1 ]] || "$REPO/scripts/check.sh" || exit 1

if ((BARCH_WINDOWS)); then
  step "Packages and system files"
  skip "Linux's (pacman, /etc, /boot): refreshed by a sync there"
else
  "$REPO/scripts/update-packages.sh"
  "$REPO/scripts/collect-system.sh"
fi

step "Git"
cd "$REPO"
git add -A
"$REPO/scripts/private-scan.sh" || { git reset -q; exit 1; }
if git diff --cached --quiet; then
  ok "No changes."
  exit 0
fi
git status --short
git commit -m "${1:-sync: $(date '+%Y-%m-%d %H:%M')}"
if git remote get-url origin >/dev/null 2>&1; then
  git push
  ok "Pushed."
fi
