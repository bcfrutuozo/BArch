# Color in what commands print, for a person at a terminal: every function here falls back to the plain command when the
# output goes to a file, a pipe or a program, and when the tool that colors is not installed. Scripts never see them.
# `command ls` (or \ls) is always the original. Colors are the terminal's, so they follow the theme (docs/machine.md, Terminal).
[[ $- == *i* ]] || return 0

export EZA_COLORS='di=1;36:da=90:uu=32:gu=90:un=33:gn=90:uR=1;31:gR=31:sn=32:sb=32:xx=90'
export BAT_THEME=ansi

# `sudo ls`, `sudo df`...: the functions below with sudo inside, since sudo itself only knows programs. Only the command
# runs as root: what paints its output (grc, bat) stays with the user. With an option of sudo's, it is the real one
__as=()
sudo() {
  if [[ -t 1 ]]; then
    local -a __as=(sudo)
    case ${1:-} in
      ls|ll|tree|cat|df|du|free|lsblk|lsof|lspci|mount|findmnt|netstat|nmap|ping|ps|ss|stat|traceroute|docker)
        if [[ $1 == ll ]]; then shift; ls -la "$@"; else "$@"; fi
        return ;;
    esac
  fi
  command sudo "$@"
}
# short, in root's red, with whose password it is (fastfetch/open.sh has it too, for the root terminal)
export SUDO_PROMPT=$'\e[0;90m[\e[1;31mroot\e[0;90m]\e[0m password of %p: '

# eza, with ls's own letters: -t and -S mean something else in it. Any other option goes to the real ls
ls() {
  local arg letters='' plain=0 sort='' back=0
  local -a opts=() names=()
  if [[ -t 1 ]] && type -P eza >/dev/null; then
    while (($#)); do
      arg=$1; shift
      case $arg in
        --) names+=("$@"); break ;;
        --*) plain=1; names+=("$arg") ;;
        -?*) letters+=${arg#-}; names+=("$arg") ;;
        *) names+=("$arg") ;;
      esac
    done
    [[ $letters == *[!lahA1dRrtS]* ]] && plain=1
    if ((!plain)); then
      local -a files=()
      for arg in "${names[@]}"; do [[ $arg == -?* ]] || files+=("$arg"); done
      [[ $letters == *l* ]] && opts+=(-l --git --header --smart-group --time-style=long-iso)
      [[ $letters == *[aA]* ]] && opts+=(-a)
      [[ $letters == *1* ]] && opts+=(-1)
      [[ $letters == *d* ]] && opts+=(-d)
      [[ $letters == *R* ]] && opts+=(-R)
      # ls puts the newest and the largest first, eza last
      [[ $letters == *t* ]] && sort=modified back=1
      [[ $letters == *S* ]] && sort=size back=1
      [[ $letters == *r* ]] && back=$((1 - back))
      if [[ -n $sort ]]; then opts+=("--sort=$sort"); else opts+=(--group-directories-first); fi
      ((back)) && opts+=(--reverse)
      command "${__as[@]}" ${__as:+env "EZA_COLORS=$EZA_COLORS"} eza --icons=auto "${opts[@]}" -- "${files[@]}"
      return
    fi
    command "${__as[@]}" ls --color=auto "${names[@]}"
  else
    command "${__as[@]}" ls --color=auto "$@"
  fi
}
alias ll='ls -la'
tree() { if [[ -t 1 ]] && type -P eza >/dev/null; then command "${__as[@]}" ${__as:+env "EZA_COLORS=$EZA_COLORS"} eza --tree --icons=auto --group-directories-first "$@"; else command "${__as[@]}" tree "$@"; fi; }

# bat only for a plain `cat file`: an option, a pipe or no file is cat's. The name of the file and a frame, no line numbers:
# what is selected with the mouse is the text alone
# shellcheck disable=SC2032
cat() {
  local file code=0
  if [[ ! -t 1 || $# -eq 0 || $1 == -* ]] || ! type -P bat >/dev/null; then command "${__as[@]}" cat "$@"; return; fi
  if ((!${#__as[@]})); then bat --style=header,grid --paging=never -- "$@"; return; fi
  for file; do
    # shellcheck disable=SC2033  # the program is what is wanted
    command sudo cat -- "$file" | bat --style=header,grid --paging=never --file-name "$file"
    ((PIPESTATUS[0])) && code=1
  done
  return "$code"
}
type -P bat >/dev/null && export MANPAGER="sh -c 'col -bx | bat -l man -p'" MANROFFOPT=-c

alias grep='grep --color=auto' diff='diff --color=auto' ip='ip -color=auto'

# df with a bar for each disk, as fastfetch's: green, yellow from 70 %, red from 90 %. Without the memory's file
# systems, and the subvolumes of one btrfs in one line. An option other than -h gets the real one
df() {
  local arg
  for arg; do [[ $arg == -* && $arg != -h ]] && { __grc df "$@"; return; }; done
  [[ -t 1 ]] || { command "${__as[@]}" df "$@"; return; }
  [[ ${1:-} == -h ]] && shift
  local -a skip=()
  (($#)) || skip=(-x tmpfs -x devtmpfs -x efivarfs -x overlay -x fuse.gvfsd-fuse -x fuse.portal)
  command "${__as[@]}" df -h "${skip[@]}" --output=pcent,size,used,avail,fstype,target "$@" | awk '
    NR == 1 { printf "\033[90m%-10s %5s %7s %7s %7s  %-9s %s\033[0m\n", "Use", "", "Size", "Used", "Free", "Type", "Mounted on"; next }
    { target = $0; sub(/^ *[^ ]+ +[^ ]+ +[^ ]+ +[^ ]+ +[^ ]+ +/, "", target)
      key = $5 == "btrfs" ? $2 " " $3 " " $4 : NR
      if (key in row) { more[row[key]]++; next }
      row[key] = ++rows; p = $1 + 0; n = int((p + 5) / 10); if (p > 0 && n == 0) n = 1
      color = p >= 90 ? 31 : p >= 70 ? 33 : 32; bar = "\033[" color "m"
      for (i = 1; i <= 10; i++) { if (i == n + 1) bar = bar "\033[90m"; bar = bar "■" }
      line[rows] = sprintf("%s \033[1;%dm%4d%%\033[0m %7s %7s \033[1m%7s\033[0m  \033[90m%-9s\033[0m \033[1;36m%s\033[0m", bar, color, p, $2, $3, $4, $5, target) }
    END { for (i = 1; i <= rows; i++) print line[i] (more[i] ? "\033[90m  and " more[i] " more of the same disk\033[0m" : "") }'
  return "${PIPESTATUS[0]}"
}

# grc paints the numbers, sizes and names of these; it reads the output, the command itself is the same. Rules of our own in
# ~/.config/grc (the package's paint every size in G red, as if it were an alarm)
__grc() {
  if [[ ! -t 1 ]] || ! type -P grc >/dev/null; then command "${__as[@]}" "$@"
  # grc knows a command by its name, and here the first one would be sudo
  elif ((${#__as[@]})); then grc --colour=on -c "conf.${__conf:-$1}" sudo "$@"
  else grc --colour=on "$@"; fi
}
for __c in findmnt free id last lsblk lsmod lsof lspci mount netstat nmap ping ps sensors ss stat traceroute uptime vmstat whois; do
  eval "$__c() { __grc $__c \"\$@\"; }"
done
unset __c
docker() {
  local __conf
  case ${1:-} in
    ps|images) __conf=docker$1; __grc docker "$@" ;;
    *) command "${__as[@]}" docker "$@" ;;
  esac
}

# the plain command opens the better program; with any option or name it is the real one
top() { if [[ -t 1 && $# -eq 0 ]] && type -P btop >/dev/null; then btop; else command top "$@"; fi; }
du() { if [[ -t 1 && $# -eq 0 ]] && type -P dust >/dev/null; then command "${__as[@]}" dust; else __grc du "$@"; fi; }
