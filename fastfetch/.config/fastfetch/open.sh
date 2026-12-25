#!/usr/bin/env bash
# fastfetch in a terminal that has just opened, then what comes after it: open.sh [command...]. For ~/.bashrc and the root
# terminal, where it runs as the user, before sudo asks the password: root runs nothing that a user can write, and only
# the user has a theme and a session to tell about.
# foot starts this before Hyprland gives the window its size: up to 0.4 s for it. Narrow windows go without the
# ciphertext, small ones without anything.
for ((i = 0; i < 20; i++)); do
  read -r rows cols < <(stty size 2>/dev/null)
  ((cols >= 95 && rows >= 24)) && break
  sleep 0.02
done
if ((rows >= 24 && cols >= 95)); then fastfetch
elif ((rows >= 24 && cols >= 66)); then fastfetch --logo none; fi
# as in ~/.config/bash/colors.bash, which a terminal opened with a command does not read
export SUDO_PROMPT=$'\e[0;90m[\e[1;31mroot\e[0;90m]\e[0m password of %p: '
(($#)) && exec "$@"
exit 0
