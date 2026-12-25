#!/usr/bin/env bash
# The block of ciphertext of the boot screen (tools/plymouth) with BArch in the middle: cipher.sh [lines]. Printed as
# fastfetch's logo, 26 columns. It fades to the edges in three steps: the terminal's own colors know light from dark.
lines=${1:-19} mid=$((${1:-19} / 2)) name=(B A r c h)
for ((y = 0; y < lines; y++)); do
  for ((x = 0; x < 9; x++)); do
    if ((y == mid && x > 1 && x < 7)); then
      ((x == 2)) && printf '\e[0;1;34m%s\e[0m ' "${name[0]}" || printf '\e[0;1m%s\e[0m ' "${name[x - 2]}"
    else
      dx=$((x - 4)) dy=$(((y - mid) * 9 / lines))
      far=$((dx * dx + dy * dy))
      if ((far <= 5)); then shade='0;90'; else shade='0;2;90'; fi
      ((far > 20)) && shade='0;38;5;236'
      printf '\e[%sm%02X' "$shade" $((RANDOM % 256))
    fi
    ((x < 8)) && printf ' '
  done
  printf '\e[0m\n'
done
