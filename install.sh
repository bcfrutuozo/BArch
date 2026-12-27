#!/usr/bin/env bash
# Fresh install: packages, configs and user services. System files are applied
# separately (./scripts/apply-system.sh) because they deserve a careful look.
set -euo pipefail
source "$(dirname "$0")/scripts/lib.sh"

# Virtual machine (testing the repo): skip hardware-specific packages
VIRT=$(systemd-detect-virt 2>/dev/null || true)
HW_ONLY='^(linux-cachyos|nvtop|gpu-screen-recorder)'
if [[ -n "$VIRT" && "$VIRT" != none ]]; then
  warn "running in a VM ($VIRT): the CachyOS kernel and the GPU recorder are skipped"
fi

step "GPU drivers"
gpu_choose
# the microcode of this CPU (the lists carry amd-ucode, from the machine they were made on)
case $(awk -F': ' '/^vendor_id/ { print $2; exit }' /proc/cpuinfo) in
  GenuineIntel) UCODE=intel-ucode ;; AuthenticAMD) UCODE=amd-ucode ;; *) UCODE="" ;;
esac
filter_hw() {
  local re='^(amd-ucode|intel-ucode)$'
  [[ -n "$VIRT" && "$VIRT" != none ]] && re+="|$HW_ONLY"
  gpu_has nvidia || re+="|$NVIDIA_ONLY"
  grep -vE "$re" || true
}
extra_packages() {   # what this machine needs that the lists may not carry: its GPU drivers, its microcode
  local v
  for v in $GPU; do [[ -n "${GPU_PACKAGES[$v]:-}" ]] && tr ' ' '\n' <<<"${GPU_PACKAGES[$v]}"; done
  [[ -n "$UCODE" && ( -z "$VIRT" || "$VIRT" == none ) ]] && echo "$UCODE"
  return 0
}

step "Repositories"
# multilib: bibliotecas de 32 bits (Steam, Proton, lib32-*); vem desligado numa instalação nova
if ! grep -q '^\[multilib\]' /etc/pacman.conf; then
  sudo sed -i '/^#\[multilib\]/{s/^#//;n;s/^#//}' /etc/pacman.conf
  ok "multilib enabled"
fi
sudo pacman -Sy

step "Base tools"
sudo pacman -S --needed --noconfirm git stow base-devel openssh

step "Official packages"
missing=$(comm -23 <( { filter_hw < "$REPO/packages/pacman.txt"; extra_packages; } | sort -u) <(pacman -Qq | sort -u))
if [[ -n "$missing" ]]; then
  # only what still exists in the repositories (renamed/removed packages would abort the whole install)
  available=$(comm -12 <(sort -u <<<"$missing") <(pacman -Slq | sort -u))
  gone=$(comm -23 <(sort -u <<<"$missing") <(sort -u <<<"$available"))
  [[ -n "$gone" ]] && warn "not in the repositories anymore (skipped): $(tr '\n' ' ' <<<"$gone")"
  [[ -n "$available" ]] && sudo pacman -S --needed $available
else
  ok "all installed"
fi

step "AUR helper (paru)"
if ! command -v paru >/dev/null; then
  tmp=$(mktemp -d)
  git clone --depth 1 https://aur.archlinux.org/paru-bin.git "$tmp/paru-bin"
  (cd "$tmp/paru-bin" && makepkg -si --noconfirm)
  rm -rf "$tmp"
fi
command -v paru >/dev/null && ok "paru" || warn "paru could not be installed"

step "AUR packages"
if command -v paru >/dev/null; then
  # packages built by hand (e.g. the custom kernel) are listed in aur-ignore.txt
  todo=$(grep -vxFf "$REPO/packages/aur-ignore.txt" "$REPO/packages/aur.txt" | filter_hw || true)
  todo=$(comm -23 <(sort -u <<<"$todo") <(pacman -Qq | sort -u))
  if [[ -n "$todo" ]]; then paru -S --needed $todo || warn "some AUR packages failed; rerun this script to retry"
  else ok "all installed"; fi
fi

step "Linking configs"
mapfile -t pkgs < <(printf '%s\n' "${!PACKAGES[@]}" | sort)
for pkg in "${pkgs[@]}"; do
  [[ -d "$REPO/$pkg" ]] || continue
  for rel in ${PACKAGES[$pkg]}; do
    [[ -e "$REPO/$pkg/$rel" ]] || continue
    if [[ -e "$HOME/$rel" && ! -L "$HOME/$rel" ]]; then
      mv "$HOME/$rel" "$HOME/$rel.pre-barch"
      warn "existing ~/$rel moved to ~/$rel.pre-barch"
    fi
    mkdir -p "$(dirname "$HOME/$rel")"
  done
  stow -d "$REPO" -t "$HOME" "$pkg"
  ok "$pkg"
done

step "Default apps"
# clip/ registers BArch Clip for the video types ("Open with"); without an explicit default
# GIO would pick it over mpv by name, so mpv is pinned (writes ~/.config/mimeapps.list)
if command -v xdg-mime >/dev/null && [[ -e /usr/share/applications/mpv.desktop ]]; then
  for t in video/mp4 video/quicktime video/x-matroska video/webm video/x-msvideo video/mpeg video/mp2t video/3gpp video/x-m4v; do
    xdg-mime default mpv.desktop "$t"
  done
  ok "mpv stays the player of videos (BArch Clip only in Open with)"
fi

if command -v xdg-mime >/dev/null; then          # pictures and PDFs are BArch View's
  # shellcheck disable=SC2046          # one type per word
  xdg-mime default barch-view.desktop $(sed -n 's/^MimeType=//p' "$REPO/apps/.local/share/applications/barch-view.desktop" | tr ';' ' ')
  xdg-mime default barch-whatsapp.desktop x-scheme-handler/whatsapp
  xdg-mime default org.neovim.nvim.desktop text/markdown          # BArch Notes only in "Open with": a README is not a note
  # shellcheck disable=SC2046
  xdg-mime default barch-files.desktop $(sed -n 's/^MimeType=//p' "$REPO/apps/.local/share/applications/barch-files.desktop" | tr ';' ' ')
  ok "BArch View opens pictures and PDFs, BArch Files the archives"
fi

step "PATH"
# os scripts do BArch ficam em ~/.local/bin: no terminal (bash) e na sessão (uwsm → Hyprland, barra)
line='export PATH="$HOME/.local/bin:$PATH"'
for f in "$HOME/.bashrc" "$HOME/.config/uwsm/env"; do
  mkdir -p "$(dirname "$f")"; touch "$f"
  # shellcheck disable=SC2088  # the message shows ~ on purpose
  grep -qF '.local/bin' "$f" || { echo "$line" >> "$f"; ok "~/.local/bin added to PATH in ${f/#$HOME/\~}"; }
done

step "Theme links"
# arquivos que o tema gera/troca em uso e por isso ficam fora do git: cria um ponto de partida
themes="$HOME/.config/hypr/themes"
if [[ -d "$themes" && ! -e "$themes/current.lua" ]]; then
  ln -sfn dark.lua "$themes/current.lua" && ok "Hyprland theme: dark (theme-auto switches it later)"
fi
step "Wallpapers"
mkdir -p "$HOME/Pictures/Wallpapers"
sudo pacman -S --needed --noconfirm python-numpy python-pillow >/dev/null
if python3 "$REPO/tools/make_wallpapers.py" "$HOME/Pictures/Wallpapers"; then     # only what is missing; the bar does the same at each start
  ok "ready in ~/Pictures/Wallpapers"
else
  warn "couldn't prepare the wallpapers (run tools/make_wallpapers.py by hand to see why)"
fi

step "AirPods daemon (librepods)"
# The bar's AirPods widget (quickshell/pods/, from thisisgm/omarchy-pods) talks to librepods and
# librepods-ctl, built from that project's daemon/ into ~/.local (the unit runs %h/.local/bin/librepods).
# Pinned: Service.qml and Model.js in pods/ match this commit; bump both together.
PODS_REPO=https://github.com/thisisgm/omarchy-pods
PODS_COMMIT=fff7fec6
# pods/librepods-scan.patch: its endless BLE scan can be turned off (librepods.service.d), or the iPhone's LE link drops
PODS_PATCH="$REPO/quickshell/.config/quickshell/pods/librepods-scan.patch"
if [[ -x "$HOME/.local/bin/librepods" && -x "$HOME/.local/bin/librepods-ctl" ]] && grep -q LIBREPODS_BLE_SCAN "$HOME/.local/bin/librepods"; then
  ok "already installed"
else
  sudo pacman -S --needed --noconfirm cmake ninja qt6-connectivity qt6-tools qt6-declarative pkgconf libpulse >/dev/null
  src="$HOME/.cache/barch/omarchy-pods"
  rm -rf "$src"
  if git clone -q "$PODS_REPO" "$src" && git -C "$src" checkout -q "$PODS_COMMIT" \
    && git -C "$src" apply "$PODS_PATCH" \
    && cmake -S "$src/daemon" -B "$src/build" -G Ninja -DBUILD_TESTING=OFF >/dev/null \
    && cmake --build "$src/build" >/dev/null && cmake --install "$src/build" --prefix "$HOME/.local" >/dev/null; then
    ok "librepods built from omarchy-pods@$PODS_COMMIT"
  else
    warn "couldn't build librepods (the AirPods widget stays empty); the build tree is in ${src/#$HOME/\~}"
  fi
fi

step "UPS driver (NUT's ragtech)"
# for barch-ups.service (agent/ups.py): only where the UPS is plugged in; the script says why it is built here
if compgen -G "/dev/serial/by-id/usb-Ragtech_*" >/dev/null; then
  sudo pacman -S --needed --noconfirm autoconf automake libtool make gcc pkgconf >/dev/null
  if "$REPO/scripts/build-ups-driver.sh"; then ok "ready"; else warn "couldn't build it: no UPS in the bar"; fi
else
  ok "no Ragtech UPS on USB (scripts/build-ups-driver.sh builds it later)"
fi

step "iPhone (BlueFerry)"
# The bar's iPhone widget and its notifications (docs/bar.md). Neither in the repos nor in the AUR: the
# packages of the GitHub release, pinned by checksum. Pairing is done in the bar's Bluetooth panel.
BLUEFERRY_VERSION=0.9.1
if pacman -Qq blueferry-backend blueferry-quickshell >/dev/null 2>&1; then
  ok "already installed"
else
  tmp=$(mktemp -d)
  if (cd "$tmp" \
      && for p in backend quickshell; do
           curl -fsSLO "https://github.com/erikwb/blueferry/releases/download/v$BLUEFERRY_VERSION/blueferry-$p-$BLUEFERRY_VERSION-1-any.pkg.tar.zst" || exit 1
         done \
      && sha256sum -c --quiet <<EOF
68bcb46049b610c1e20c7d73881a03a423ccb86edc1ce896330ff2a334294227  blueferry-backend-$BLUEFERRY_VERSION-1-any.pkg.tar.zst
ac1059cda1c2890d72ba37f822355a2dc1c9bbbe34dc6c0595f8ea6c2efe0a87  blueferry-quickshell-$BLUEFERRY_VERSION-1-any.pkg.tar.zst
EOF
     ) && sudo pacman -U --needed --noconfirm "$tmp"/*.pkg.tar.zst; then
    ok "BlueFerry $BLUEFERRY_VERSION (pair the iPhone in the bar's Bluetooth panel)"
  else
    warn "couldn't install BlueFerry (the iPhone widget stays hidden)"
  fi
  rm -rf "$tmp"
fi

step "Vulkan format fix (games)"
# VK_LAYER_BARCH_format_fix: hides A2R10G10B10 from games, whose red and blue Hyprland swaps on
# NVIDIA (HDR in DOOM Eternal); loads only with BARCH_VK_FORMAT_FIX=1, set by the launchers in games/
if bash "$REPO/tools/vk-format-fix/build.sh" >/dev/null; then ok "layer built into ~/.local/lib/barch"; else warn "couldn't build the Vulkan format fix (tools/vk-format-fix/build.sh)"; fi

step "Frame times (games)"
# VK_LAYER_BARCH_frames: when a game hands over each frame, for BArch Control's Performance (docs/performance.md);
# loads only with BARCH_FRAMES=1, set by the launchers in games/
if bash "$REPO/tools/vk-frames/build.sh" >/dev/null; then ok "layer built into ~/.local/lib/barch"; else warn "couldn't build the frame times' layer (tools/vk-frames/build.sh)"; fi

step "BArch Control"
# control/: the window (barch control) and barch-lightsd, the lights and the mouse's buttons
if bash "$REPO/control/build-linux.sh" >/dev/null; then ok "built into control/build/linux"; else warn "couldn't build BArch Control (barch control build)"; fi
# the other programs' file dialogs and "show in folder" go to BArch Files, once it is there
if "$REPO/control/desktop/files.sh" on >/dev/null; then ok "BArch Files opens and saves for the other programs"; else warn "file dialogs stay GTK's (barch files integrate on)"; fi

step "Voice control (barch-voice)"
# whisper.cpp + model, piper + the pt_BR voice (quickshell/voice/setup.sh); the daemon runs
# without them and says so in the bar, so a missing piece is not fatal here
if bash "$REPO/quickshell/.config/quickshell/voice/setup.sh" --install; then ok "whisper.cpp, model and piper voice"; else warn "voice control incomplete (barch voice setup)"; fi

step "User services"
systemctl --user daemon-reload || true
# os listados em lib.sh + os que estavam ligados na máquina original (packages/user-services.txt)
services=("${USER_SERVICES[@]}")
[[ -f "$REPO/packages/user-services.txt" ]] && mapfile -t -O "${#services[@]}" services < "$REPO/packages/user-services.txt"
for s in $(printf '%s\n' "${services[@]}" | sort -u); do
  [[ -z "$s" ]] && continue
  if [[ -n "$VIRT" && "$VIRT" != none ]] && grep -qE "gpu-screen-recorder|gsr-" <<<"$s"; then continue; fi
  systemctl --user enable "$s" >/dev/null 2>&1 && ok "$s" || warn "could not enable $s"
done

step "Done"
echo "  Next: ./scripts/apply-system.sh   (kernel cmdline, mkinitcpio, limine, fstab…)"
