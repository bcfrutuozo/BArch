#!/usr/bin/env bash
# Linux: builds BArch Control, barch-sensors and barch-lightsd into control/build/linux, where `barch control` and
# the services run them, and restarts the services that are running. By install.sh, update.sh and
# `barch control build`.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
cd "$here"
[[ -f build/linux/build.ninja ]] || cmake --preset linux
cmake --build --preset linux
systemctl --user try-restart barch-sensors.service barch-lightsd.service 2>/dev/null || true
