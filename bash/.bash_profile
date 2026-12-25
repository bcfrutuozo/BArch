#
# ~/.bash_profile
#

[[ -f ~/.bashrc ]] && . ~/.bashrc

# Autologin on tty1 (getty@tty1.service.d/autologin.conf) starts Hyprland under uwsm, by its desktop
# entry: the bare "hyprland" gives other unit names and XDG_CURRENT_DESKTOP. may-start only accepts a
# local login shell on VT 1 with no session running, so tty2+ and ssh stay plain shells (the way out
# if Hyprland does not start). exec: leaving Hyprland must not leave an unlocked shell behind.
# Nothing is written on the screen on the way (cursor hidden too): the boot must not tell that it logs in by
# itself. uwsm sends the same messages to the journal: journalctl -b -t uwsm
if [[ $(tty) == /dev/tty1 ]] && command -v uwsm >/dev/null && uwsm check may-start >/dev/null 2>&1; then
  printf '\e[?25l\e[H\e[2J'
  exec uwsm start -e -D Hyprland hyprland.desktop >/dev/null 2>&1
fi
