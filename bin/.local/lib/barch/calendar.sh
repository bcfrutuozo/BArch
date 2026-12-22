# shellcheck shell=bash
# barch: calendar: a second calendar (CalDAV, the mail server's) in the bar's agenda, next to iCloud.
# The sync only reads; an edit is one event sent to the server (agent/calendar_event.py).
# Sourced by bin/.local/bin/barch, which defines the globals ($PROG, $JSON, $REPO, $STATE, $BARCH).
# The address and the user carry the domain, so the whole configuration lives in ~/.config/barch/calendar, not here.

cmd_calendar() {
  local dir="$HOME/.config/barch/calendar" data="$HOME/.local/share/calendars/mail/Calendar"
  local status="$HOME/.local/share/vdirsyncer/status-mail/mail.collections"
  local refused="$dir/refused" url user pass out
  case "${1:-}" in
    connect)
      [[ -t 0 ]] || { echo "$PROG: run it in a terminal, it asks for the password" >&2; return 1; }
      read -rp "Calendar address (https://...): " url
      read -rp "User: " user
      read -rsp "Password: " pass; echo
      [[ $url == https://* && -n $user && -n $pass ]] || { echo "$PROG: address (https), user and password are needed" >&2; return 1; }
      (umask 077; mkdir -p "$dir"; printf '%s' "$pass" >"$dir/password"; calendar_config "$url" "$user" >"$dir/config")
      rm -f "$refused" "$status"
      cmd_calendar sync || return
      echo "Connected: $(find "$data" -name '*.ics' | wc -l) items; the bar follows it every 15 minutes."
      ;;
    sync)
      [[ -r $dir/config ]] || { echo "$PROG: no calendar yet: $PROG calendar connect" >&2; return 1; }
      # A wrong password is tried once: the server's fail2ban would ban this desktop after a few.
      [[ ! -e $refused ]] || { echo "$PROG: the server refused the password: $PROG calendar connect" >&2; return 1; }
      mkdir -p "$data"
      # the timer and the bar (on opening its calendar) may ask together
      exec 9>"$dir/lock"; flock -w 60 9 || return 75
      # --force-delete: the server is the truth, and vdirsyncer stops for good when its last event is deleted.
      if ! out=$({ [[ -e $status ]] || vdirsyncer -c "$dir/config" discover < <(yes); } 2>&1 \
        && vdirsyncer -c "$dir/config" sync --force-delete 2>&1); then
        printf '%s\n' "$out" >&2
        if grep -qiE '\b40[13]\b|unauthorized|forbidden' <<<"$out"; then touch "$refused"; return 1; fi
        # 75: the server is out of reach (NAS off, VPN changing); the timer tries again, nothing to report
        if grep -qiE 'cannot connect|timeout|disconnected|\b50[234]\b' <<<"$out"; then return 75; fi
        return 1
      fi
      ;;
    event | edit | new | delete)
      out=$(python3 "$REPO/agent/calendar_event.py" "$@") || { printf '%s\n' "$out"; return 1; }
      [[ $1 == event ]] || cmd_calendar sync >/dev/null 2>&1   # saved already; the next sync brings it otherwise
      printf '%s\n' "$out"
      ;;
    *) usage_error "calendar connect|sync|event <uid>|delete <uid>|edit <uid> [--title=] [--date=] [--start=] [--end=] [--place=]|new --title= --date= [...]" ;;
  esac
}

# One calendar at its exact address: discovery would ask /.well-known/caldav, which the proxy refuses (403).
calendar_config() {
  cat <<EOC
[general]
status_path = "~/.local/share/vdirsyncer/status-mail/"

[pair mail]
a = "mail_remote"
b = "mail_local"
collections = null
conflict_resolution = "a wins"

[storage mail_remote]
type = "caldav"
url = $(jq -Rn --arg v "$1" '$v')
username = $(jq -Rn --arg v "$2" '$v')
password.fetch = ["command", "cat", "~/.config/barch/calendar/password"]
read_only = true

[storage mail_local]
type = "filesystem"
path = "~/.local/share/calendars/mail/Calendar/"
fileext = ".ics"
EOC
}
