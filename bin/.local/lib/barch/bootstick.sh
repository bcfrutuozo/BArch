# shellcheck shell=bash
# barch: bootstick: the Arch live USB stick kept on the newest monthly ISO (barch-bootstick.timer).
# Sourced by bin/.local/bin/barch, which defines the globals ($PROG, $JSON, $REPO, $STATE, $BARCH).
#
# The stick is a FAT32 partition that holds other files too (BIOS images, test tools), so it is never formatted:
# the ISO is extracted into it (archiso finds its files by /boot/<uuid>.uuid, any filesystem label works) and
# only what the last ISO put there is replaced. The marker file .barch-bootstick at its root names the stick and
# lists those paths, one per line ("EFI/BOOT", not "EFI": the rest of EFI/ is the user's). FAT needs no root:
# udisks mounts it for the session's user.

BOOTSTICK_MIRROR=${BARCH_ARCHISO_MIRROR:-https://geo.mirror.pkgbuild.com/iso/latest}
BOOTSTICK_MARK=.barch-bootstick
BOOTSTICK_CACHE=${XDG_CACHE_HOME:-$HOME/.cache}/barch/archiso
BOOTSTICK_STATE=$STATE/bootstick.json

# bootstick_find: the mount point of the stick in $STICK, mounting it when needed ($STICK_MOUNTED_BY_US=1).
# Only USB FAT partitions are looked at; one mounted just to look inside is unmounted again.
STICK="" STICK_MOUNTED_BY_US=0
bootstick_find() {
  local dev mnt
  STICK="" STICK_MOUNTED_BY_US=0
  while read -r dev mnt; do
    if [[ -n $mnt ]]; then
      [[ -f $mnt/$BOOTSTICK_MARK ]] && { STICK=$mnt; return 0; }
      continue
    fi
    mnt=$(udisksctl mount --no-user-interaction -b "$dev" 2>/dev/null | sed -n 's/^Mounted .* at //p') || continue
    mnt=${mnt%.}
    [[ -n $mnt ]] || continue
    if [[ -f $mnt/$BOOTSTICK_MARK ]]; then STICK=$mnt STICK_MOUNTED_BY_US=1; return 0; fi
    udisksctl unmount --no-user-interaction -b "$dev" >/dev/null 2>&1
  done < <(bootstick_candidates)
  return 1
}
# the FAT partitions of USB disks, "PATH MOUNTPOINT" (lsblk gives TRAN only for the disk; -r writes a space as \x20)
bootstick_candidates() {
  local disk dev fs mnt
  while read -r disk; do
    while read -r dev fs mnt; do
      [[ $fs == vfat ]] && printf '%s %b\n' "$dev" "$mnt"
    done < <(lsblk -rnpo PATH,FSTYPE,MOUNTPOINT "$disk")
  done < <(lsblk -dnpo PATH,TRAN | awk '$2 == "usb" { print $1 }')
}
bootstick_release() {
  ((STICK_MOUNTED_BY_US)) || return 0
  sync
  udisksctl unmount --no-user-interaction -b "$(findmnt -no SOURCE "$STICK")" >/dev/null 2>&1
}

# the newest ISO's version on the mirror (2026.12.01). bootstick_latest <retries>: 15 s apart, for the timer, which
# may fire as the machine wakes up (or be suspended half way), before the network is back
bootstick_latest() {
  curl -fsS --max-time 30 --retry "${1:-0}" --retry-delay 15 --retry-all-errors "$BOOTSTICK_MIRROR/" | grep -oE 'archlinux-[0-9]{4}\.[0-9]{2}\.[0-9]{2}-x86_64\.iso"' \
    | grep -oE '[0-9]{4}\.[0-9]{2}\.[0-9]{2}' | sort -u | tail -1
}

bootstick_save() {   # bootstick_save <ok> <error> <stick version> <latest>
  mkdir -p "$STATE"
  jq -n --argjson ok "$1" --arg error "$2" --arg stick "$3" --arg latest "$4" --argjson at "$(date +%s)" \
    '{at: $at, ok: $ok, error: $error, stick: $stick, latest: $latest}' > "$BOOTSTICK_STATE.tmp" \
    && mv "$BOOTSTICK_STATE.tmp" "$BOOTSTICK_STATE"
}
bootstick_fail() { bootstick_save false "$1" "${2:-}" "${3:-}"; bootstick_release; logger -t barch-bootstick -- "failed: $1"; die 1 "$1"; }

# bootstick_write <extracted ISO dir>: the new files go to .barch-new on the stick first, the old ones go only
# once all of the new are there and compared, so a pulled stick or a full one leaves the old ISO bootable.
bootstick_write() {
  local src=$1 new=$STICK/.barch-new p top manifest=()
  rm -rf "$new"
  mkdir -p "$new"
  for top in "$src"/*; do
    top=${top##*/}
    if [[ $top == EFI ]]; then
      for p in "$src"/EFI/*; do manifest+=("EFI/${p##*/}"); done
    else
      manifest+=("$top")
    fi
  done
  for p in "${manifest[@]}"; do
    mkdir -p "$new/$(dirname "$p")"
    cp -R "$src/$p" "$new/$p" || return 1
  done
  sync
  diff -rq "$src" "$new" >/dev/null || { echo "the copy on the stick differs from the ISO" >&2; return 1; }
  # the old ISO's paths, then the new ones moved into place
  while IFS= read -r p; do
    [[ -n $p && $p != /* && $p != *..* ]] && rm -rf "${STICK:?}/$p"
  done < <(grep -v '^#' "$STICK/$BOOTSTICK_MARK")
  for p in "${manifest[@]}"; do
    rm -rf "${STICK:?}/$p"
    mkdir -p "$STICK/$(dirname "$p")"
    mv "$new/$p" "$STICK/$p" || return 1
  done
  rm -rf "$new"
  { echo "# barch bootstick: what the last Arch ISO put on this stick (replaced by the next one)"
    printf '%s\n' "${manifest[@]}"; } > "$STICK/$BOOTSTICK_MARK"
  sync
}

# The signed binaries: the Secure Boot key's half is the root helper's (barch-bootstick-sign@latest.service, see
# /usr/local/bin/barch-bootstick-sign). It downloads the newest ISO, verifies it and signs these three, then leaves
# the ISO and them in $BOOTSTICK_RUN, root's and read only for us; nothing written here is ever signed.
BOOTSTICK_RUN=/run/barch-bootstick
BOOTSTICK_SIGNED=(EFI/BOOT/BOOTx64.EFI arch/boot/x86_64/vmlinuz-linux boot/memtest86+/memtest86x64.efi)
BOOTSTICK_SUMS=$STATE/bootstick-signed.b2   # b2sums of the signed binaries last put on the stick

bootstick_helper() {   # bootstick_helper <latest|clean>
  systemctl start --no-ask-password "barch-bootstick-sign@$1.service"
}
# bootstick_trusted <path>...: owned by root and writable by no one else, nor is any folder up to /run
bootstick_trusted() {
  local p d
  for p in "$@" "$BOOTSTICK_RUN" "$BOOTSTICK_RUN/signed"; do
    [[ -e $p && ! -L $p ]] || return 1
    [[ $(stat -c %u "$p") == 0 ]] || return 1
    (( (8#$(stat -c %a "$p") & 8#022) == 0 )) || return 1
  done
  for p in "$@"; do
    d=$(dirname "$p")
    while [[ $d == "$BOOTSTICK_RUN"/* ]]; do
      [[ $(stat -c %u "$d") == 0 ]] && (( (8#$(stat -c %a "$d") & 8#022) == 0 )) || return 1
      d=$(dirname "$d")
    done
  done
}
bootstick_signed_list() {   # the signed binaries the helper made (memtest may be missing from an ISO)
  local p
  for p in "${BOOTSTICK_SIGNED[@]}"; do [[ -f $BOOTSTICK_RUN/signed/$p ]] && echo "$p"; done
}
bootstick_stick_signed() {   # the stick still holds the signed binaries this machine put there
  [[ -s $BOOTSTICK_SUMS ]] && (cd "$STICK" && b2sum -c --status "$BOOTSTICK_SUMS") 2>/dev/null
}
bootstick_save_sums() {
  mkdir -p "$STATE"
  (cd "$STICK" && b2sum -- "$@") > "$BOOTSTICK_SUMS.tmp" && mv "$BOOTSTICK_SUMS.tmp" "$BOOTSTICK_SUMS"
}

bootstick_update() {
  local force=$1 latest have iso dir free need ver p signed=()
  need curl; need bsdtar; need b2sum; need jq; need udisksctl
  bootstick_find || { bootstick_save true "the stick is not plugged in" "" ""; echo "the boot stick is not plugged in"; return 0; }
  have=$(tr -d '\r\n' < "$STICK/arch/version" 2>/dev/null)
  latest=$(bootstick_latest 8) || true
  [[ -n $latest ]] || bootstick_fail "the mirror did not answer ($BOOTSTICK_MIRROR)" "$have"
  if [[ $have == "$latest" && $force != 1 ]] && bootstick_stick_signed; then
    bootstick_save true "" "$have" "$latest"; bootstick_release
    echo "the boot stick is up to date ($have, signed)"; return 0
  fi

  echo "asking the signing helper for Arch $latest (download, signature check, Secure Boot signing)"
  if ! bootstick_helper latest; then
    p=$(jq -r '.error // empty' "$BOOTSTICK_RUN/status.json" 2>/dev/null)
    bootstick_fail "the signing helper failed: ${p:-see journalctl -u barch-bootstick-sign@latest}" "$have" "$latest"
  fi
  ver=$(jq -r 'select(.ok) | .version' "$BOOTSTICK_RUN/status.json" 2>/dev/null)
  [[ $ver =~ ^[0-9]{4}\.[0-9]{2}\.[0-9]{2}$ ]] || bootstick_fail "the signing helper left no result" "$have" "$latest"
  iso=$BOOTSTICK_RUN/archlinux-$ver-x86_64.iso
  mapfile -t signed < <(bootstick_signed_list)
  ((${#signed[@]} >= 2)) || bootstick_fail "the signing helper left no signed binaries" "$have" "$ver"
  bootstick_trusted "$iso" "$BOOTSTICK_RUN/status.json" "${signed[@]/#/$BOOTSTICK_RUN/signed/}" \
    || bootstick_fail "the helper's output in $BOOTSTICK_RUN is not root's alone; not using it" "$have" "$ver"

  if [[ $have == "$ver" && $force != 1 ]]; then
    # same ISO, only the signatures missing: the three files are replaced one by one (tmp, then rename)
    echo "signing the binaries of Arch $ver on $STICK"
    for p in "${signed[@]}"; do
      cmp -s "$BOOTSTICK_RUN/signed/$p" "$STICK/$p" && continue
      if ! { cp "$BOOTSTICK_RUN/signed/$p" "$STICK/$p.barch-tmp" && mv "$STICK/$p.barch-tmp" "$STICK/$p"; }; then
        rm -f "$STICK/$p.barch-tmp"; bootstick_helper clean || true
        bootstick_fail "could not write $p to the stick" "$have" "$ver"
      fi
    done
    sync
  else
    dir=$BOOTSTICK_CACHE/extract
    rm -rf "$dir"; mkdir -p "$dir"
    bsdtar -xf "$iso" -C "$dir" || { bootstick_helper clean || true; bootstick_fail "could not extract $iso" "$have" "$ver"; }
    chmod -R u+w "$dir"
    [[ $(tr -d '\r\n' < "$dir/arch/version") == "$ver" ]] || bootstick_fail "$iso holds another version" "$have" "$ver"
    for p in "${signed[@]}"; do cp "$BOOTSTICK_RUN/signed/$p" "$dir/$p"; done
    bootstick_helper clean || true
    free=$(df -B1 --output=avail "$STICK" | tail -1)
    need=$(( $(du -sb "$dir" | cut -f1) + 64 * 1024 * 1024 ))
    ((free > need)) || bootstick_fail "not enough room on the stick for Arch $ver (needs $((need / 1048576)) MiB free)" "$have" "$ver"
    echo "writing $ver to $STICK"
    bootstick_write "$dir" || { rm -rf "$STICK/.barch-new"; bootstick_fail "writing to the stick failed; the old ISO is still there" "$have" "$ver"; }
    rm -rf "${dir:?}"
  fi
  bootstick_helper clean || true
  bootstick_save_sums "${signed[@]}"
  bootstick_save true "" "$ver" "$latest"
  bootstick_release
  logger -t barch-bootstick -- "updated ${have:-?} -> $ver (signed)"
  if [[ $have == "$ver" ]]; then
    echo "the boot stick's Arch $ver is now signed for Secure Boot"
    "$BARCH" notify --low --app "Boot stick" "Arch $ver signed on the boot stick" "It now boots from Limine with Secure Boot on." >/dev/null 2>&1 || true
  else
    echo "the boot stick now has Arch $ver, signed (was ${have:-unknown})"
    "$BARCH" notify --low --app "Boot stick" "Arch $ver on the boot stick" "Updated from ${have:-an unknown version} and signed for Secure Boot; the BIOS files were kept." >/dev/null 2>&1 || true
  fi
}

cmd_bootstick() {
  local sub=${1:-status} force=0
  (($#)) && shift
  case $sub in
    status)
      local found=false at="" have="" last=null latest is_signed=false
      if bootstick_find; then
        found=true; have=$(tr -d '\r\n' < "$STICK/arch/version" 2>/dev/null); at=$STICK
        bootstick_stick_signed && is_signed=true
        bootstick_release
      fi
      latest=$(bootstick_latest 2>/dev/null) || latest=""
      [[ -r $BOOTSTICK_STATE ]] && last=$(cat "$BOOTSTICK_STATE")
      show "$(jq -n --argjson found $found --arg mount "$at" --arg stick "$have" --arg latest "$latest" --argjson last "$last" --argjson signed $is_signed \
                '{ok: true, found: $found, mount: $mount, stick: $stick, signed: $signed, latest: $latest, last: $last}')" \
        'if .found then "stick: Arch \(.stick)\(if .signed then ", signed" else ", NOT signed for Secure Boot" end) (\(.mount)); mirror: \(if .latest == "" then "no answer" else .latest end)\(if .latest != "" and .stick != .latest then " (update pending)" else "" end)"
         else "the boot stick is not plugged in (mirror: \(.latest))" end
         + (if .last and (.last.ok | not) then "\nlast run failed: \(.last.error)" else "" end)' ;;
    update)
      [[ ${1:-} == --force ]] && force=1
      bootstick_update "$force" ;;
    init)
      local dir=${1:-} p
      [[ -n $dir && -d $dir ]] || usage_error "bootstick init <mount point of the stick>"
      [[ -f $dir/arch/version && -d $dir/boot ]] || die 1 "$dir does not hold an extracted Arch ISO (arch/version, boot/)"
      [[ $(findmnt -no FSTYPE -T "$dir") == vfat ]] || die 1 "$dir is not a FAT partition"
      { echo "# barch bootstick: what the last Arch ISO put on this stick (replaced by the next one)"
        for p in arch boot loader EFI/BOOT shellx64.efi syslinux.cfg; do [[ -e $dir/$p ]] && echo "$p"; done
      } > "$dir/$BOOTSTICK_MARK"
      sync
      echo "marked $dir as the boot stick (Arch $(cat "$dir/arch/version"))" ;;
    *) usage_error "bootstick: expected status, update [--force] or init <mount point>" ;;
  esac
}
