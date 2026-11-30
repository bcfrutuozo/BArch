#
# ~/.bash_profile
#

[[ -f ~/.bashrc ]] && . ~/.bashrc

# Autologin on tty1 (getty@tty1.service.d/autologin.conf) starts Hyprland under uwsm, by its desktop
# entry: the bare "hyprland" gives other unit names and XDG_CURRENT_DESKTOP. may-start only accepts a
# local login shell on VT 1 with no session running, so tty2+ and ssh stay plain shells (the way out
# if Hyprland does not start). exec: leaving Hyprland must not leave an unlocked shell behind.
if [[ $(tty) == /dev/tty1 ]] && command -v uwsm >/dev/null && uwsm check may-start; then
  exec uwsm start -e -D Hyprland hyprland.desktop
fi
