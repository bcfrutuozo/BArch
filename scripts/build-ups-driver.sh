#!/usr/bin/env bash
# NUT's `ragtech` driver, for the UPS (agent/ups.py), into ~/.local/share/barch/nut/ragtech. The driver is newer than
# NUT 2.8.5, the one in Arch: once a package brings /usr/lib/nut/ragtech, agent/ups.py takes that one and this has
# nothing to do. Pinned: the commit tried with the UPS here. Only the driver is kept, nothing goes to the system.
set -euo pipefail

NUT_REPO=https://github.com/networkupstools/nut.git
NUT_COMMIT=425175de1641ad86d6c6d7e03df4ff22f4003dfe
dest="$HOME/.local/share/barch/nut"

if [[ -x /usr/lib/nut/ragtech ]]; then echo "NUT's package has the driver"; exit 0; fi
if [[ -x "$dest/ragtech" && "$(cat "$dest/commit" 2>/dev/null)" == "$NUT_COMMIT" ]]; then echo "already built"; exit 0; fi

mkdir -p "$dest"
src="$HOME/.cache/barch/nut"
rm -rf "$src"
git init -q "$src"
git -C "$src" fetch -q --depth 1 "$NUT_REPO" "$NUT_COMMIT"
git -C "$src" checkout -q FETCH_HEAD
cd "$src"
if ! { ./autogen.sh \
       && ./configure --without-all --with-serial --with-drivers=ragtech --without-docs --without-python \
            --without-nut-monitor --without-systemdsystemunitdir --without-systemdtmpfilesdir --without-udev-dir \
            --with-user="$(id -un)" --with-group="$(id -gn)" --prefix="$dest/prefix" \
       && make -j"$(nproc)"; } > "$dest/build.log" 2>&1; then
  echo "NUT did not build: $dest/build.log" >&2
  exit 1
fi
install -m 755 drivers/ragtech "$dest/ragtech.new"
mv "$dest/ragtech.new" "$dest/ragtech"
echo "$NUT_COMMIT" > "$dest/commit"
rm -rf "$src"
echo "built: $dest/ragtech"
