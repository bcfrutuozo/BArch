# Moving around and finding again (docs/machine.md, Terminal). Each piece only if its program is installed.
[[ $- == *i* ]] || return 0

# cd as always, and with a piece of the name of a folder already visited it goes there from anywhere (`cdi`: a list)
export _ZO_DOCTOR=0
type -P zoxide >/dev/null && eval "$(zoxide init bash --cmd cd)"

# Ctrl+R: the history as a list that filters while you type; Ctrl+T: a file into the line; Alt+C: into a folder.
# The terminal's own colors, so it follows the theme
if type -P fzf >/dev/null; then
  export FZF_DEFAULT_OPTS="--height=45% --layout=reverse --border=rounded --info=inline-right --prompt='❯ ' --pointer='▌' \
--color=16,fg:-1,bg:-1,hl:5,fg+:-1:bold,bg+:236,hl+:13:bold,prompt:4,pointer:5,info:8,border:8,spinner:5,header:8,gutter:-1"
  if type -P fd >/dev/null; then
    export FZF_CTRL_T_COMMAND='fd --hidden --exclude .git' FZF_ALT_C_COMMAND='fd --type d --hidden --exclude .git'
  fi
  type -P bat >/dev/null && export FZF_CTRL_T_OPTS="--preview='[ -d {} ] && ls -A {} || bat --style=plain --color=always --line-range=:200 {}'"
  eval "$(fzf --bash)"
fi
