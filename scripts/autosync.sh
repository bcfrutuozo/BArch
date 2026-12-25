#!/usr/bin/env bash
# The same BArch on both systems without anyone asking: brought from GitHub at the logon, sent to it at the logoff.
#   ./scripts/autosync.sh login       # update.sh apply when GitHub is newer, then what a logoff could not send
#   ./scripts/autosync.sh logoff      # Windows' logoff script: push, held at most a minute
#   ./scripts/autosync.sh push        # what is only here: quick checks, commit, push. Nothing to send: exit 0 at once
# Linux: the rule repo-update and barch-autosync.service; Windows: barch-theme, and the logoff script of
# scripts/windows-logoff.ps1. sync.sh stays the full save (every
# check, the package lists, the system files); this one checks only the files that changed. When anything looks wrong
# nothing is sent, the files stay as they are and a notification says why.
# ~/.config/barch/no-autosync turns it off; the log is ~/.local/state/barch/autosync.log.
set -uo pipefail
source "$(dirname "$0")/lib.sh"
cd "$REPO" || exit 1
STATE=${XDG_STATE_HOME:-$HOME/.local/state}/barch
LOG=$STATE/autosync.log
mkdir -p "$STATE"

say() { printf '%s %s\n' "$(date '+%F %T')" "$*" >> "$LOG"; }
notify() {   # notify <title> <text>
  if ((BARCH_WINDOWS)); then
    BARCH_TITLE=$1 BARCH_TEXT=$2 powershell.exe -NoProfile -Command '
      [void][Windows.UI.Notifications.ToastNotificationManager, Windows.UI.Notifications, ContentType = WindowsRuntime]
      $x = [Windows.UI.Notifications.ToastNotificationManager]::GetTemplateContent([Windows.UI.Notifications.ToastTemplateType]::ToastText02)
      $t = $x.GetElementsByTagName("text")
      [void]$t.Item(0).AppendChild($x.CreateTextNode($env:BARCH_TITLE))
      [void]$t.Item(1).AppendChild($x.CreateTextNode($env:BARCH_TEXT))
      $id = "{1AC14E77-02E7-4E5D-B744-2EB1AE5198B7}\WindowsPowerShell\v1.0\powershell.exe"
      [Windows.UI.Notifications.ToastNotificationManager]::CreateToastNotifier($id).Show([Windows.UI.Notifications.ToastNotification]::new($x))' >/dev/null 2>&1
  else
    "$REPO/bin/.local/bin/barch" notify --app BArch -- "$1" "$2" >/dev/null 2>&1
  fi
  return 0
}
# at the logoff nobody sees a notification: the reason waits for the next logon
refuse() {
  say "not sent: $1"
  printf '%s\n' "$1" > "$STATE/autosync-failed"
  exit 1
}

changed() { git diff --cached --name-only -z --diff-filter=d; }

# what must never be public, by name and by content (private-scan.sh has the patterns of this house)
secrets() {
  local names hits
  names=$(git diff --cached --name-only --diff-filter=d | grep -iE '(^|/)(\.env|id_(rsa|ed25519|ecdsa)|password|secrets?\.[a-z]+)$|\.(pem|key|p12|pfx|kdbx|ovpn)$')
  [[ -z $names ]] || { echo "a file that looks secret: $(head -1 <<<"$names")"; return 1; }
  hits=$(git diff --cached -U0 --no-color --no-ext-diff | grep -E '^\+' | grep -cE 'BEGIN [A-Z ]*PRIVATE KEY-----|gh[pousr]_[A-Za-z0-9]{30}|github_pat_[A-Za-z0-9_]{40}|sk-ant-[A-Za-z0-9_-]{20}|AKIA[0-9A-Z]{16}|xox[baprs]-[A-Za-z0-9-]{20}')
  ((hits == 0)) || { echo "$hits line(s) that look like a key or a token"; return 1; }
}

# the staged files only: does each one still parse?
checks() {
  local f
  while IFS= read -r -d '' f; do
    [[ -f $f && ! -L $f ]] || continue
    case $f in
      *.json) jq empty "$f" >/dev/null 2>&1 ;;
      *.lua) ! command -v luac >/dev/null || luac -p "$f" >/dev/null 2>&1 ;;
      *.py) python3 -c 'import ast,sys; ast.parse(open(sys.argv[1], encoding="utf-8").read())' "$f" >/dev/null 2>&1 ;;
      *) if [[ $f == *.sh || $(head -c 64 "$f" | tr -d '\0' | head -1) =~ ^#!.*(bash|/sh) ]]; then bash -n "$f" 2>/dev/null; fi ;;
    esac || { echo "$f does not parse"; return 1; }
  done < <(changed)
}

push() {
  local branch files n why system
  branch=$(git symbolic-ref -q --short HEAD) || refuse "no branch is checked out"
  if [[ -z $(git status --porcelain) && -z $(git rev-list -1 HEAD --not --remotes=origin) ]]; then say "nothing to send"; return 0; fi
  for why in MERGE_HEAD rebase-merge rebase-apply CHERRY_PICK_HEAD; do
    [[ ! -e $(git rev-parse --git-path "$why") ]] || refuse "a merge or a rebase is half done"
  done
  # before any commit: one made on top of an old version would have to be merged by hand, files not committed are not in the way
  why=$("$REPO/scripts/update.sh" check) || refuse "GitHub did not answer"
  grep -qx 'behind=0' <<<"$why" || refuse "the other system sent something first: Update BArch, then these files go too"
  if [[ -n $(git status --porcelain) ]]; then
    [[ -z $(git diff --cached --name-only) ]] || refuse "files are staged by hand (git add): commit or unstage them"
    git add -A || refuse "git add failed"
    why=$(secrets) && why=$(checks) || { git reset -q; refuse "$why"; }
    if ! why=$("$REPO/scripts/private-scan.sh" 2>&1); then
      git reset -q; refuse "the private scan stopped it: ./scripts/private-scan.sh after git add"
    fi
    n=$(git diff --cached --name-only | wc -l)
    files=$(git diff --cached --name-only | head -3 | paste -sd ' ' | sed 's/ /, /g')
    ((n > 3)) && files+=" and $((n - 3)) more"
    system=Linux; ((BARCH_WINDOWS)) && system=Windows
    git commit -q -m "auto: from $system at logoff: $files" >> "$LOG" 2>&1 || { git reset -q; refuse "git commit failed"; }
  fi
  GIT_TERMINAL_PROMPT=0 GCM_INTERACTIVE=never GIT_SSH_COMMAND="ssh -o BatchMode=yes -o ConnectTimeout=10" \
    git -c http.lowSpeedLimit=1000 -c http.lowSpeedTime=15 push -q origin "HEAD:refs/heads/$branch" >> "$LOG" 2>&1 \
    || refuse "committed here, but GitHub did not take it (see autosync.log)"
  rm -f "$STATE/autosync-failed"
  say "sent $(git rev-parse --short HEAD) ($branch)"
}

login() {
  local st out rc=0
  st=$("$REPO/scripts/update.sh" check) || { say "login: GitHub did not answer"; exit 1; }
  if ! grep -qx 'behind=0' <<<"$st"; then
    out=$(BARCH_AUTO=1 "$REPO/scripts/update.sh" apply 2>&1) || rc=$?
    out=$(sed 's/\x1b\[[0-9;]*m//g' <<<"$out")
    printf '%s\n' "$out" >> "$LOG"
    say "login: update.sh apply ended with $rc"
    notify "$( ((rc)) && echo "BArch was not fully updated" || echo "BArch updated")" \
      "$( ((rc)) || sed -n 's/^text=//p' <<<"$st"; grep -E '^  [!✗]' <<<"$out" | sed 's/^  //' | head -3)"
  fi
  # a logoff that sent nothing (no network, a power cut in the middle): once more, now that someone reads why
  [[ $rc == 0 ]] && ! (push) && notify "BArch: not on both systems yet" "$(cat "$STATE/autosync-failed" 2>/dev/null)"
  return "$rc"
}

main() {
  [[ ! -e $HOME/.config/barch/no-autosync ]] || { say "off (no-autosync)"; return 0; }
  if [[ ${1:-} == logoff ]]; then
    local rc=0
    say "logoff: started"
    timeout -k 5 60 bash "$REPO/scripts/autosync.sh" push || rc=$?
    say "logoff: ended with $rc"
    return "$rc"
  fi
  # one at a time; a lock older than ten minutes is of one that was cut short
  local lock=$STATE/autosync.lock
  [[ -z $(find "$lock" -maxdepth 0 -mmin +10 2>/dev/null) ]] || rmdir "$lock"
  mkdir "$lock" 2>/dev/null || { say "another one is running"; return 0; }
  # shellcheck disable=SC2064  # the path as it is now
  trap "rmdir '$lock' 2>/dev/null" EXIT
  tail -n 500 "$LOG" > "$LOG.tmp" 2>/dev/null; mv -f "$LOG.tmp" "$LOG"
  case ${1:-} in
    login) login ;;
    push) push ;;
    *) echo "usage: autosync.sh login|push|logoff" >&2; return 2 ;;
  esac
}
main "$@"
exit
