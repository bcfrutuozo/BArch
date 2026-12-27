#!/usr/bin/env bash
# The other programs' side of BArch Files (Linux): "show in folder", the default for folders, and the "open" and "save"
# dialogs. Written here and not linked by stow: they name a program that has to be built first, or no dialog would open.
#   files.sh on | off | status        (barch files integrate)
set -euo pipefail
exe=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)/build/linux/barch-files-bus
data=${XDG_DATA_HOME:-$HOME/.local/share} conf=${XDG_CONFIG_HOME:-$HOME/.config}/xdg-desktop-portal/hyprland-portals.conf
services=$data/dbus-1/services portal=$data/xdg-desktop-portal/portals/barch.portal
names=(org.freedesktop.FileManager1 org.freedesktop.impl.portal.desktop.barch)
mark='# written by control/desktop/files.sh (barch files integrate)'

put() {   # <file> < text: only over what is ours
  if [[ -e $1 ]] && ! grep -qF "$mark" "$1"; then echo "$1 is not ours: left as it is" >&2; cat >/dev/null; return 1; fi
  mkdir -p "$(dirname "$1")"
  { echo "$mark"; cat; } >"$1"
}
reload() {
  busctl --user call org.freedesktop.DBus /org/freedesktop/DBus org.freedesktop.DBus ReloadConfig >/dev/null 2>&1 || true
  systemctl --user try-restart xdg-desktop-portal.service 2>/dev/null || true          # it reads its files only when it starts
}

case ${1:-status} in
  on)
    [[ -x $exe ]] || { echo "not built: barch control build" >&2; exit 1; }
    for n in "${names[@]}"; do printf '[D-BUS Service]\nName=%s\nExec=%s\n' "$n" "$exe" | put "$services/$n.service"; done
    printf '[portal]\nDBusName=%s\nInterfaces=org.freedesktop.impl.portal.FileChooser;\nUseIn=Hyprland;\n' "${names[1]}" | put "$portal"
    printf '[preferred]\ndefault=hyprland;gtk\norg.freedesktop.impl.portal.FileChooser=barch;gtk\n' | put "$conf"
    xdg-mime default barch-files.desktop inode/directory
    reload
    echo "on" ;;
  off)
    for f in "$conf" "$portal" "${names[@]/#/$services/}"; do
      [[ $f == "$services"/* ]] && f+=.service
      if [[ -f $f ]] && grep -qF "$mark" "$f"; then rm "$f"; fi
    done
    reload
    echo "off: the dialogs are GTK's again (the default for folders stays: xdg-mime default <program> inode/directory)" ;;
  status)
    [[ -f $conf ]] && grep -qF "$mark" "$conf" && echo "dialogs: BArch Files" || echo "dialogs: the system's"
    echo "folders: $(xdg-mime query default inode/directory)"
    echo "show in folder: $(ps -o comm= -p "$(busctl --user status org.freedesktop.FileManager1 2>/dev/null | sed -n 's/^PID=//p')" 2>/dev/null || echo 'started when asked')" ;;
  *) echo "usage: files.sh on | off | status" >&2; exit 2 ;;
esac
