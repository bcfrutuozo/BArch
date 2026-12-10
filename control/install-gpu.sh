#!/usr/bin/env bash
# Linux: builds barch-gpu (control/src/gpu) and installs it as root's, with its boot unit
# (system/files/etc/systemd/system/barch-gpu.service). Run by hand, it asks for sudo; it does not enable the
# unit: try the values first (docs/machine.md "GPU tuning"), then `sudo systemctl enable --now barch-gpu`.
# Again after a change under control/src/gpu (update.sh says so).
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/.." && pwd)
unit=$repo/system/files/etc/systemd/system/barch-gpu.service

[[ -f $here/build/linux/build.ninja ]] || (cd "$here" && cmake --preset linux)
cmake --build "$here/build/linux" --target barch-gpu
sudo install -Dm755 "$here/build/linux/barch-gpu" /usr/local/bin/barch-gpu
sudo install -Dm644 "$unit" /etc/systemd/system/barch-gpu.service
sudo systemctl daemon-reload
echo "barch-gpu installed. Try:   sudo barch-gpu apply --core 350 --mem 2500 --max 3000"
echo "            then at boot:   sudo systemctl enable --now barch-gpu nvidia-persistenced"
