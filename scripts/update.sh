#!/usr/bin/env bash
# Is there a newer BArch on GitHub, and bringing it here. The same on Linux and Windows (Git Bash), so that both
# run one version, which is origin/main.
#   ./scripts/update.sh check      # fetches; key=value lines, exit 1 when GitHub could not be asked
#   ./scripts/update.sh apply      # fast-forwards (never a merge, never over local changes), then what the new files need
# At startup barch-events (Linux) and barch-theme (Windows) run the check, and autosync.sh applies it.
set -uo pipefail
source "$(dirname "$0")/lib.sh"
cd "$REPO" || exit 1

case $(uname -s) in MINGW* | MSYS*) WINDOWS=1 ;; *) WINDOWS=0 ;; esac
STATE=${XDG_STATE_HOME:-$HOME/.local/state}/barch
RETRY=$STATE/update-from          # the commit an update started at, kept while one of its steps has not succeeded

# without credentials: the repo is public, and nothing may ask for a password at startup
fetch() {
  local url
  url=$(git remote get-url origin) || return 1
  [[ $url =~ ^(git@github\.com:|ssh://git@github\.com/)(.+)$ ]] && url="https://github.com/${BASH_REMATCH[2]}"
  GIT_TERMINAL_PROMPT=0 git -c credential.helper= -c http.lowSpeedLimit=1000 -c http.lowSpeedTime=15 \
    fetch -q --no-tags "$url" '+refs/heads/*:refs/remotes/origin/*'
}

# the refs this machine follows: main, and the current branch when it is on GitHub too
targets() {
  local b
  echo origin/main
  b=$(git symbolic-ref -q --short HEAD) || return 0
  [[ $b != main ]] && git rev-parse -q --verify "refs/remotes/origin/$b" >/dev/null && echo "origin/$b"
  return 0
}

check() {
  local branch behind unpushed unmerged dirty refs text="" here=()
  fetch || { echo "error=GitHub did not answer"; return 1; }
  mapfile -t refs < <(targets)
  branch=$(git symbolic-ref -q --short HEAD || echo detached)
  behind=$(git rev-list --count "${refs[@]}" ^HEAD) || return 1
  unpushed=$(git rev-list --count HEAD --not "${refs[@]}") || return 1
  unmerged=$(git rev-list --count HEAD ^origin/main) || return 1
  dirty=$(git status --porcelain | wc -l)
  dirty=$((dirty))
  local pending=0
  [[ -s $RETRY ]] && pending=1
  if ((behind)); then
    text="$behind new commit(s): $(git log -1 --format=%s "${refs[@]}" ^HEAD)"
  fi
  ((behind == 0 && pending)) && text="The last update has a step to redo"
  ((dirty)) && here+=("$dirty file(s) not committed")
  ((unpushed)) && here+=("$unpushed commit(s) not pushed")
  ((unmerged > unpushed)) && here+=("$((unmerged - unpushed)) commit(s) of $branch not in main")
  local local_text="" i
  for i in "${here[@]}"; do local_text+="${local_text:+, }$i"; done
  printf '%s\n' "branch=$branch" "head=$(git rev-parse --short HEAD)" "behind=$behind" "unpushed=$unpushed" \
    "unmerged=$unmerged" "dirty=$dirty" "pending=$pending" "text=$text" "local=$local_text"
}

# touched <regex>: did the update change such a path?
touched() { grep -qE "$1" <<<"$CHANGED"; }

steps_linux() {
  local rc=0
  if touched '^systemd/'; then systemctl --user daemon-reload || rc=1; fi
  if touched '^quickshell/\.config/quickshell/voice/(voice\.py|.*\.json|.*\.md)$'; then systemctl --user try-restart barch-voice.service || rc=1; fi
  if touched '^agent/.*\.py$'; then systemctl --user try-restart barch-events.service || rc=1; fi
  if touched '^packages/|^scripts/lib\.sh$|^install\.sh$'; then warn "Packages or links changed: ./install.sh"; fi
  if touched '^system/'; then warn "System files changed: ./scripts/apply-system.sh"; fi
  if touched '^control/(src|qml|CMake|build-linux)|^quickshell/\.config/quickshell/(ui|center|hypr|packages|backup|torrents|music|video|books|armory)/' && [[ -d control/build/linux ]]; then
    step "Building BArch Control"
    bash control/build-linux.sh || { warn "BArch Control was not built: barch control build"; rc=1; }
  fi
  if touched '^tools/vk-frames/' && [[ -f $HOME/.local/lib/barch/libVkLayer_barch_frames.so ]]; then
    bash tools/vk-frames/build.sh >/dev/null || { warn "The frame times' layer was not built: tools/vk-frames/build.sh"; rc=1; }
  fi
  if touched '^control/src/gpu/' && [[ -x /usr/local/bin/barch-gpu ]]; then warn "barch-gpu changed: control/install-gpu.sh"; fi
  if touched '^quickshell/\.config/quickshell/lock/'; then warn "The lock screen changed: hypr/scripts/lock.sh --relaunch, while unlocked"; fi
  return "$rc"
}

steps_windows() {
  local rc=0 code
  if touched '^control/(src|qml|CMake|build-windows)|^quickshell/\.config/quickshell/(ui|center|backup|torrents|music|video|books|armory)/'; then
    step "Building BArch Control"
    MSYS2_ARG_CONV_EXCL='*' cmd.exe /d /c "$(cygpath -w "$REPO/control/build-windows.bat")" || { warn "The build failed (is BArch Control open?)"; rc=1; }
  fi
  if touched '^control/dictation/' && [[ ${BARCH_AUTO:-} == 1 ]]; then
    # nobody asked for this update (autosync.sh): Windows' permission window waits for a click
    warn "Dictation changed: Update BArch, in the tray's theme menu"
    rc=1
  elif touched '^control/dictation/'; then
    step "Installing Dictation (Windows asks for permission)"
    code='$p = Start-Process powershell.exe -Verb RunAs -Wait -PassThru -ArgumentList "-NoProfile","-ExecutionPolicy","Bypass","-File",("`"" + $env:BARCH_INSTALL + "`""); exit $p.ExitCode'
    BARCH_INSTALL=$(cygpath -w "$REPO/control/dictation/install.ps1") powershell.exe -NoProfile -Command "$code" || { warn "Dictation was not installed"; rc=1; }
  fi
  return "$rc"
}

apply() {
  local from refs r
  step "BArch"
  fetch || die "GitHub did not answer."
  mapfile -t refs < <(targets)
  from=$(git rev-parse HEAD)
  [[ -s $RETRY ]] && git merge-base --is-ancestor "$(<"$RETRY")" HEAD 2>/dev/null && from=$(<"$RETRY")
  for r in "${refs[@]}"; do
    git merge-base --is-ancestor "$r" HEAD && continue
    git merge-base --is-ancestor HEAD "$r" || die "This machine and $r both have new commits: they have to be merged by hand."
    git merge -q --ff-only "$r" || die "Nothing was changed: a file edited here would be overwritten (see above)."
  done
  CHANGED=$(git diff --name-only "$from" HEAD)
  if [[ -z $CHANGED ]]; then
    ok "Already the newest ($(git rev-parse --short HEAD))."
    return 0
  fi
  git log --oneline "$from..HEAD"
  mkdir -p "$STATE"
  echo "$from" > "$RETRY"
  if ((WINDOWS)); then steps_windows; else steps_linux; fi || die "Updated to $(git rev-parse --short HEAD), but a step failed: run it again to retry."
  rm -f "$RETRY"
  ok "Updated to $(git rev-parse --short HEAD)."
}

# one function and an exit: the update may replace this very file while it runs
main() {
  case ${1:-check} in
    check) check ;;
    apply) apply ;;
    *) echo "usage: update.sh check|apply" >&2; return 2 ;;
  esac
}
main "$@"
exit
