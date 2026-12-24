#!/usr/bin/env bash
# backup/windows.sh: the Windows side's backup, into the restic repository `barch backup` uses on the NAS.
#   bash backup/windows.sh run | status | list | restore [SNAPSHOT] <path>... | install
# Runs in Git Bash as the user, never elevated. Its snapshots carry the host "<computer>-windows": both systems of
# the dual boot have the same computer name, and "latest" or the retention of one must never touch the other's.
# install: a scheduled task, daily at 13:00, at the next chance when the PC was off or in Linux.
set -uo pipefail
[[ ${OSTYPE:-} == msys* || ${OSTYPE:-} == cygwin* ]] || { echo "Windows only; on Linux: barch backup" >&2; exit 1; }

here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
user=$(cygpath -m "$USERPROFILE")
state=$USERPROFILE/.local/state/barch/backup; state=$(cygpath -u "$state")
conf=$(cygpath -u "$USERPROFILE")/.config/barch
BACKUP_REPO=
# shellcheck source=/dev/null
[[ -r $conf/backup-windows.conf ]] && source "$conf/backup-windows.conf"      # optional: BACKUP_REPO=<//server/share/... or URL>
export RESTIC_REPOSITORY=${BACKUP_REPO:-//NASfrutuozo/organization/desktops/bcfrutuozo/restic}
RESTIC_PASSWORD_FILE=$(cygpath -m "$conf/backup/password"); export RESTIC_PASSWORD_FILE
host=$(hostname)-windows
mkdir -p "$state"

save_state() {   # save_state <true|false> <error> [summary json]: the same last.json barch writes on Linux
  jq -n --argjson ok "$1" --arg error "$2" --argjson summary "${3:-null}" --argjson at "$(date +%s)" --arg repo "$RESTIC_REPOSITORY" \
    '{at: $at, ok: $ok, error: $error, repo: $repo, summary: $summary}' > "$state/last.json.tmp" && mv "$state/last.json.tmp" "$state/last.json"
}
toast() {   # a Windows notification: a backup that fails in silence is no backup
  BARCH_TOAST=$1 powershell.exe -NoProfile -Command '
    [void][Windows.UI.Notifications.ToastNotificationManager, Windows.UI.Notifications, ContentType = WindowsRuntime]
    $x = [Windows.UI.Notifications.ToastNotificationManager]::GetTemplateContent([Windows.UI.Notifications.ToastTemplateType]::ToastText02)
    $t = $x.GetElementsByTagName("text")
    [void]$t.Item(0).AppendChild($x.CreateTextNode("BArch backup failed"))
    [void]$t.Item(1).AppendChild($x.CreateTextNode($env:BARCH_TOAST))
    $id = "{1AC14E77-02E7-4E5D-B744-2EB1AE5198B7}\WindowsPowerShell\v1.0\powershell.exe"
    [Windows.UI.Notifications.ToastNotificationManager]::CreateToastNotifier($id).Show([Windows.UI.Notifications.ToastNotification]::new($x))' >/dev/null 2>&1 || true
}
fail() { save_state false "$1"; toast "$1"; echo "backup: $1" >&2; exit 1; }

# what is worth having written down on a reinstall: the installed programs and BArch's scheduled tasks
inventory() {
  local dir=$state/windows; mkdir -p "$dir"
  winget export -o "$(cygpath -w "$dir/winget.json")" --accept-source-agreements --disable-interactivity >/dev/null 2>&1
  BARCH_DIR=$(cygpath -w "$dir") powershell.exe -NoProfile -Command '
    Get-ScheduledTask -TaskPath "\" | Where-Object TaskName -match "^(BArch|Dictation|RTSS|LimineFirst)" |
      ForEach-Object { Export-ScheduledTask $_.TaskName | Set-Content -Encoding utf8 (Join-Path $env:BARCH_DIR ($_.TaskName + ".xml")) }' >/dev/null 2>&1
  return 0
}

run() {
  local tries files p out rc summary mark
  [[ -s $conf/backup/password ]] || fail "no password file ($conf/backup/password)"
  # right after the logon the network may still be coming up
  for ((tries = 0; ; tries++)); do
    restic cat config >/dev/null 2>"$state/last.err" && break
    ((tries < 10)) || fail "the repository on the NAS cannot be opened: $(grep -v '^$' "$state/last.err" | tail -1)"
    sleep 30
  done
  inventory
  files=$(mktemp); out=$(mktemp)
  while IFS= read -r p; do
    p=${p%$'\r'}
    [[ -z $p || $p == '#'* ]] && continue
    [[ $p == ?:/* ]] || p=$user/$p
    [[ -e $p ]] && printf '%s\n' "$p"
  done < "$here/include-windows.txt" > "$files"
  [[ -s $files ]] || fail "include-windows.txt matched no existing path"
  restic backup --files-from-verbatim "$(cygpath -m "$files")" --exclude-file "$(cygpath -m "$here/exclude.txt")" \
    --exclude-file "$(cygpath -m "$here/exclude-windows.txt")" --exclude-caches --exclude-cloud-files \
    --host "$host" --tag auto --tag windows --group-by host --json > "$out" 2>"$state/last.err"
  rc=$?
  summary=$(jq -c 'select(.message_type == "summary")' "$out" | tail -1)
  rm -f "$files" "$out"
  # 3 = some files could not be read (held open by a program): the snapshot was still made; which ones is in last.err
  [[ ($rc == 0 || $rc == 3) && -n $summary ]] || fail "restic backup failed (exit $rc): $(grep -v '^$' "$state/last.err" | tail -1)"

  # once a week, whichever day the PC is in Windows: old snapshots of this side out, a tenth of the data read back
  mark=$state/windows-weekly
  [[ -e $mark ]] || touch "$mark"
  if [[ -n $(find "$mark" -mmin +10000) ]]; then
    restic unlock --quiet 2>/dev/null
    restic forget --host "$host" --group-by host --keep-daily 14 --keep-weekly 8 --keep-monthly 12 --prune --quiet 2>"$state/weekly.err" \
      || fail "the backup is in, but restic forget failed: $(grep -v '^$' "$state/weekly.err" | tail -1)"
    restic check --read-data-subset="$((10#$(date +%V) % 10 + 1))/10" >/dev/null 2>"$state/weekly.err" \
      || fail "the backup is in, but restic check failed: $(grep -v '^$' "$state/weekly.err" | tail -1)"
    touch "$mark"
  fi
  save_state true "" "$summary"
  status
}

status() {
  [[ -s $state/last.json ]] || { echo "backup: never ran"; return; }
  jq -r '"backup: " + (if .ok then "ok" else "FAILED: \(.error)" end) + " · \(.at | strflocaltime("%Y-%m-%d %H:%M"))"
    + (if .summary then " · \(.summary.total_files_processed) files, \(.summary.total_bytes_processed / 1048576 | floor) MB, \(.summary.data_added_packed / 1048576 | floor) MB sent in \(.summary.total_duration | floor) s, snapshot \(.summary.snapshot_id[0:8])" else "" end)' "$state/last.json"
}

restore() {
  local snap=latest target inc=() p
  [[ ${1:-} =~ ^([0-9a-f]{8,}|latest)$ ]] && { snap=$1; shift; }
  (($#)) || { echo "restore [SNAPSHOT] <path>..." >&2; exit 2; }
  target=$user/Restore/$snap-$(date +%Y%m%d-%H%M)
  for p; do
    p=$(cygpath -m "$p")
    [[ $p == ?:/* ]] || p=$user/$p
    inc+=(--include "/${p:0:1}${p:2}")      # restic keeps C:/Users/... as /C/Users/...
  done
  MSYS_NO_PATHCONV=1 restic restore "$snap" --host "$host" --target "$target" "${inc[@]}" && echo "restored into $target"
}

install_task() {
  BARCH_SCRIPT=$(cygpath -w "$here/windows.sh") BARCH_BASH=$(cygpath -w "$(cygpath -m /)/bin/bash.exe") powershell.exe -NoProfile -Command '
    $ErrorActionPreference = "Stop"
    $a = New-ScheduledTaskAction -Execute "$env:SystemRoot\System32\conhost.exe" -Argument ("--headless `"{0}`" -l `"{1}`" run" -f $env:BARCH_BASH, $env:BARCH_SCRIPT)
    $t = New-ScheduledTaskTrigger -Daily -At 13:00
    $s = New-ScheduledTaskSettingsSet -StartWhenAvailable -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -MultipleInstances IgnoreNew -ExecutionTimeLimit (New-TimeSpan -Hours 6)
    $p = New-ScheduledTaskPrincipal -UserId ([Security.Principal.WindowsIdentity]::GetCurrent().Name) -LogonType Interactive -RunLevel Limited
    [void](Register-ScheduledTask -TaskName "BArch Backup" -Action $a -Trigger $t -Settings $s -Principal $p -Force)
    "task BArch Backup: next run " + (Get-ScheduledTaskInfo "BArch Backup").NextRunTime'
}

case ${1:-status} in
  run) run ;;
  status) status ;;
  list) restic snapshots --compact --no-lock --host "$host" ;;
  restore) shift; restore "$@" ;;
  install) install_task ;;
  *) echo "usage: bash backup/windows.sh run | status | list | restore [SNAPSHOT] <path>... | install" >&2; exit 2 ;;
esac
