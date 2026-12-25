# The prompt of BArch, for bash on any machine: [user@machine] path  branch ●changes $
#
# Who and where at a glance: the machine is green only where BARCH_LOCAL=1 was set before this file was read (this
# desktop) and nobody came in by ssh; anywhere else it is orange, so a machine that forgot to say what it is
# looks like another one. Root is red, with a #, everywhere, and red means nothing else here: a command that failed
# leaves its code in yellow. A command of 5 s or more leaves how long it took.
# One file, no dependencies: copy it to another machine and source it from its .bashrc (docs/machine.md, Terminal).
[[ $- == *i* && ${BASH_VERSINFO[0]} -ge 5 ]] || return 0

__p_started=0 __p_note='' __p_fail='' __p_git='' __p_end=''

# printed after Enter, before the command runs: when it started. The subscript is evaluated, nothing is printed
PS0='${__p_nothing[__p_started=EPOCHSECONDS]}'

__p_branch() {
  __p_git=''
  local dir=$PWD line branch='' changes=0
  # not over the network (a share that is away would hold the prompt), and git only inside a repository
  case $dir in /mnt/*|/run/user/*) return ;; esac
  while [[ ! -e $dir/.git ]]; do [[ -n $dir ]] || return; dir=${dir%/*}; done
  # fsmonitor off: a repository's own config must not run a program because someone walked into it
  while IFS= read -r line; do
    case $line in
      '# branch.head '*) branch=${line#'# branch.head '} ;;
      '#'*) ;;
      *) ((changes++)) ;;
    esac
  done < <(timeout 1 git --no-optional-locks -c core.fsmonitor=false status --porcelain=v2 --branch 2>/dev/null)
  [[ -n $branch ]] || return
  __p_git=$' \ue0a0 '$branch
  ((changes)) && __p_git+=" ●$changes"
}

__p_prompt() {
  local code=$? took=0
  __p_note='' __p_end=$'\e[1;34m'
  if ((__p_started)); then                        # an empty Enter tells nothing again
    took=$((EPOCHSECONDS - __p_started))
    if ((took >= 3600)); then __p_note=" $((took / 3600))h$((took % 3600 / 60))m"
    elif ((took >= 60)); then __p_note=" $((took / 60))m$((took % 60))s"
    elif ((took >= 5)); then __p_note=" ${took}s"; fi
    if ((code && code != 130)); then __p_fail=" ✘ $code" __p_end=$'\e[1;33m'; else __p_fail=''; fi
  else
    __p_fail=''
  fi
  __p_started=0
  __p_branch
  return "$code"
}

__p_setup() {
  local where='\e[1;38;5;208m' who end
  [[ ${BARCH_LOCAL:-} == 1 && -z ${SSH_CONNECTION:-} ]] && where='\e[1;32m'
  who=$where end='\[${__p_end}\]\$'
  ((EUID == 0)) && who='\e[1;31m' end='\[\e[1;31m\]\$'
  # the variables are expanded once, as text: a branch called $(something) stays a name
  PS1="\[\e[0;90m\][\[$who\]\u\[\e[0;90m\]@\[$where\]\h\[\e[0;90m\]] \[\e[1;36m\]\w\[\e[0;34m\]\${__p_git}"
  PS1+="\[\e[0;90m\]\${__p_note}\[\e[0;33m\]\${__p_fail} $end\[\e[0m\] "
  # first, or another entry would have changed \$? already
  [[ ${PROMPT_COMMAND[*]} == *__p_prompt* ]] || PROMPT_COMMAND=(__p_prompt "${PROMPT_COMMAND[@]}")
}
__p_setup
unset -f __p_setup
