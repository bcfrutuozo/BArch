#
# ~/.bashrc
#

# If not running interactively, don't do anything
[[ $- != *i* ]] && return

export PATH="$HOME/.local/bin:$PATH"

# the prompt: green because this is the desktop (docs/machine.md, Terminal)
BARCH_LOCAL=1
PS1='[\u@\h \W]\$ '
[[ -r ~/.config/bash/prompt.bash ]] && . ~/.config/bash/prompt.bash

# color in what ls, cat, df, ps... print
[[ -r ~/.config/bash/colors.bash ]] && . ~/.config/bash/colors.bash

# cd that remembers folders, Ctrl+R with a list. After the prompt, whose PROMPT_COMMAND has to be the first
[[ -r ~/.config/bash/tools.bash ]] && . ~/.config/bash/tools.bash

# another machine turns the window's background orange while it lasts
ssh() { if [[ -t 0 && -t 1 ]] && type -P ssh-tint >/dev/null; then ssh-tint "$@"; else command ssh "$@"; fi; }

# the machine at a glance: `fetch`, and by itself in every terminal window (not in a bash inside another program)
alias fetch=fastfetch
if [[ -t 1 && -x ~/.config/fastfetch/open.sh && $(cat "/proc/$PPID/comm" 2>/dev/null) == foot ]]; then ~/.config/fastfetch/open.sh; fi
