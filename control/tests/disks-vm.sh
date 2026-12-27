#!/usr/bin/env bash
# tests/disks-vm.sh <build folder>: formats and writes whole disks, where there is nothing to lose. A virtual machine with this
# system's files (read only, what it writes goes to its own memory) and four disks that are files in a temporary folder; it runs as
# this user, so no disk of the machine can be reached from it. Needs qemu and KVM. A minute.
set -euo pipefail
if [[ -z ${BARCH_PART:-}${2:-} ]]; then          # both halves at once, each in a machine of its own
  BARCH_PART=1 bash "$0" "$1" & a=$!; BARCH_PART=2 bash "$0" "$1" & b=$!; r=0; wait $a || r=1; wait $b || r=1; exit $r
fi
part=${BARCH_PART:-1}
build=$(realpath "${1:?the build folder}")
t=$(mktemp -d "${TMPDIR:-/tmp}/barch-disks-vm-XXXXXX")
trap 'rm -rf -- "$t"' EXIT
k=$(uname -r)
mkdir -p "$t/i/m" "$t/i/ro" "$t/i/rw" "$t/i/new"

# ---- the first program: loads what mounts this system's files, and goes into them
cat > "$t/init.c" <<'C'
#include <fcntl.h>
#include <stdio.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
static void ok(int r, const char *what) { if (r) perror(what); }
int main(int argc, char **argv) {
    (void)argc; (void)argv;
    FILE *l = fopen("/m/list", "r");
    char n[256];
    while (l && fscanf(l, "%255s", n) == 1) { int f = open(n, O_RDONLY); ok((int)syscall(SYS_finit_module, f, "", 4), n); close(f); }
    ok(mount("host", "/ro", "9p", MS_RDONLY, "trans=virtio,version=9p2000.L,msize=512000,cache=loose"), "9p");
    ok(mount("rw", "/rw", "tmpfs", 0, "size=2g"), "tmpfs");
    mkdir("/rw/u", 0755); mkdir("/rw/w", 0755);
    ok(mount("o", "/new", "overlay", 0, "lowerdir=/ro,upperdir=/rw/u,workdir=/rw/w"), "overlay");
    ok(mount("proc", "/new/proc", "proc", 0, 0), "proc"); ok(mount("sys", "/new/sys", "sysfs", 0, 0), "sys");
    ok(mount("dev", "/new/dev", "devtmpfs", 0, 0), "dev"); ok(mount("run", "/new/run", "tmpfs", 0, 0), "run"); ok(mount("tmp", "/new/tmp", "tmpfs", 0, 0), "tmp");
    ok(chroot("/new"), "chroot"); ok(chdir("/"), "chdir");
    const int shell = fork();
    if (!shell) { char *a[] = {"/bin/bash", "BARCH_IN", 0}, *e[] = {"PATH=/usr/bin", "HOME=/root", "LANG=C.UTF-8", 0}; execve(a[0], a, e); perror("bash"); _exit(1); }
    waitpid(shell, 0, 0);
    sync();
    reboot(RB_POWER_OFF);
}
C
cat > "$t/in.sh" <<'S'
exec 2>&1
set -u
mkdir -p /run/dbus /run/udev /dev/pts; mount -t devpts devpts /dev/pts
/usr/lib/systemd/systemd-udevd --daemon 2>/dev/null
modprobe -a usb-storage loop dm-crypt vfat nls_iso8859-1 2>/dev/null
udevadm trigger --action=add; for _ in 1 2 3 4 5 6 7 8; do udevadm settle; sleep 0.5; [[ -b /dev/sdd ]] && break; done
dbus-daemon --system --fork --nopidfile
/usr/lib/udisks2/udisksd >/run/udisksd.log 2>&1 & sleep 2.5
c=BUILD/disks_vm; bad=0
say() { if [[ $1 == 0 ]]; then echo "ok    $2"; else echo "FAIL  $2"; bad=1; fi; }
by() { local d; for d in /sys/block/sd?; do [[ $(cat "$d/device/model" | xargs) == "$1" ]] && basename "$d"; done; }
A=/dev/$(by ALPHA) B=/dev/$(by BETA) C=/dev/$(by GAMMA) D=/dev/$(by DELTA)
dd if=/dev/urandom of=/tmp/i.img bs=1M count=40 status=none; printf '\x55\xaa' | dd of=/tmp/i.img bs=1 seek=510 conv=notrunc status=none; xz -0k /tmp/i.img
if [[ HALF == 1 ]]; then
$c list
$c list | grep -q "^$A .*(free)"; say $? "a stick may be written"
for f in vfat ext4 ntfs btrfs; do
  $c format "$A" "$f" NAME; r=$?; udevadm settle
  [[ $r == 0 && $(lsblk -no FSTYPE,LABEL "${A}1" | xargs) == "$f NAME" ]]; say $? "formatted as $f"
done
$c format "$A" vfat CARD; mkdir -p /run/media/root/CARD; mount "${A}1" /run/media/root/CARD; echo x > /run/media/root/CARD/x
$c format "$A" vfat AGAIN; r=$?; [[ $r == 0 && -z $(findmnt -no TARGET "${A}1") ]]; say $? "one mounted by the user is let go first"
$c write "$A" /tmp/i.img; r=$?; [[ $r == 0 ]] && cmp -n $((40<<20)) "$A" /tmp/i.img; say $? "an image written, byte by byte the same"
$c format "$A" ext4 X wipe; r=$?; [[ $r == 0 && -z $(dd if="$A" bs=1M skip=150 count=20 status=none | tr -d '\0' | head -c1) ]]; say $? "zeros over everything"
$c write "$A" /tmp/i.img.xz; r=$?; [[ $r == 0 ]] && cmp -n $((40<<20)) "$A" /tmp/i.img; say $? "a packed one too"
# ---- what must not happen
before() { sha256sum "$1" | cut -d' ' -f1; }
echo -n pass | cryptsetup luksFormat -q --pbkdf pbkdf2 --pbkdf-force-iterations 1000 "$B" - ; udevadm settle
s=$(before "$B"); $c format "$B" vfat NO; r=$?; [[ $r != 0 && $s == "$(before "$B")" ]]; say $? "an encrypted one is refused, untouched"
$c write "$B" /tmp/i.img; r=$?; [[ $r != 0 && $s == "$(before "$B")" ]]; say $? "and no image goes on it"
mkfs.ext4 -qF -U 11111111-2222-3333-4444-555555555555 "$C"; udevadm settle; echo "UUID=11111111-2222-3333-4444-555555555555 /mnt/mine ext4 noauto 0 0" >> /etc/fstab
s=$(before "$C"); $c write "$C" /tmp/i.img; r=$?; [[ $r != 0 && $s == "$(before "$C")" ]]; say $? "one in fstab is refused, untouched"
$c write "$D" /tmp/i.img; r=$?; [[ $r != 0 && -z $(head -c 1M "$D" | tr -d '\0' | head -c1) ]]; say $? "one too small is refused before a byte"
$c format /dev/vda vfat NO; r=$?; [[ $r != 0 && -z $(head -c 1M /dev/vda | tr -d '\0' | head -c1) ]]; say $? "one inside the machine is refused, untouched"
$c write /dev/nothing /tmp/i.img; [[ $? != 0 ]]; say $? "one that is not there"
python3 -c "import os,time; f=os.open('$A',os.O_RDWR|os.O_EXCL); time.sleep(30)" & held=$!; sleep 1
$c write "$A" /tmp/i.img; [[ $? != 0 ]]; say $? "one another program holds is refused by the kernel"; kill $held; wait $held 2>/dev/null
s=$(before "$C"); $c table "$C" gpt; r=$?; $c capacity "$C"; [[ $r != 0 && $? != 0 && $s == "$(before "$C")" ]]; say $? "fstab's is refused for these too"
$c table /dev/vda gpt; [[ $? != 0 ]]; say $? "and the one inside the machine"
EXTRA
else
# ---- one partition at a time: files go in, and have to be there after whatever is done around or to them
m=/run/m; mkdir -p $m
fill() { mount "$1" $m && mkdir -p "$m/a folder/deep" && cp /usr/bin/bash "$m/a folder/bash" && cp /tmp/i.img "$m/a folder/deep/i.img" && for n in 1 2 3 4 5 6 7 8 9; do echo "$n ação" > "$m/f$n.txt"; done; (cd $m && find . -type f -not -path './lost+found*' -not -path './System Volume*' -exec sha256sum {} + | sort) > /tmp/sums; umount $m; }
kept() { mount -o ro "$1" $m 2>/dev/null || return 1; (cd $m && find . -type f -not -path './lost+found*' -not -path './System Volume*' -exec sha256sum {} + | sort) | cmp -s - /tmp/sums; local r=$?; umount $m; return $r; }
mib() { echo $(( $(blockdev --getsize64 "$1") >> 20 )); }
inside() { mount -o ro "$1" $m; local r; r=$(( $(stat -f -c '%b*%S' $m) >> 20 )); umount $m; echo "$r"; }          # how big the file system says it is
$c table "$A" gpt && $c add "$A" 1 300 vfat ONE && $c add "$A" 301 500 ext4 two; udevadm settle
[[ $(lsblk -nro FSTYPE,LABEL "${A}1" "${A}2" | xargs) == "vfat ONE ext4 two" ]]; say $? "two partitions made, each with its own"
$c parts "$A"
fill "${A}1"; cp /tmp/sums /tmp/sums1; fill "${A}2"
$c resize "$A" 2 900; r=$?; [[ $r == 0 && $(mib "${A}2") -ge 899 && $(inside "${A}2") -gt 700 ]] && kept "${A}2"; say $? "ext4 grown, the files in it"
$c resize "$A" 2 250; r=$?; [[ $r == 0 && $(mib "${A}2") -le 251 && $(inside "${A}2") -lt 250 ]] && kept "${A}2"; say $? "ext4 shrunk"; e2fsck -fn "${A}2" >/dev/null 2>&1; say $? "and in order"
cp /tmp/sums1 /tmp/sums; kept "${A}1"; say $? "the one beside it never noticed"
$c resize "$A" 2 40; [[ $? != 0 && $(mib "${A}2") -ge 249 ]]; say $? "no smaller than its files"
$c resize "$A" 1 600; [[ $? != 0 && $(mib "${A}1") == 300 ]]; say $? "no bigger than the room beside it"
$c label "$A" 2 other; r=$?; [[ $r == 0 && $(lsblk -no LABEL "${A}2" | xargs) == other ]]; say $? "renamed"
$c type "$A" 1 efi; r=$?; udevadm settle; [[ $r == 0 && $(lsblk -no PARTTYPE "${A}1" | xargs) == c12a7328* ]]; say $? "its type changed"
$c repair "$A" 2; say $? "repaired"
$c remove "$A" 2; r=$?; udevadm settle; [[ $r == 0 && ! -b ${A}2 && -b ${A}1 ]] && kept "${A}1"; say $? "one deleted, the other kept"
for f in ntfs btrfs vfat; do
  $c pformat "$A" 1 vfat X >/dev/null; $c remove "$A" 1 >/dev/null; $c add "$A" 1 700 $f DATA; udevadm settle; fill "${A}1"; s0=$(mib "${A}1"); $c room "$A" 1
  $c resize "$A" 1 400; r=$?; [[ $r == 0 && $(mib "${A}1") -le 401 && $(inside "${A}1") -le 400 ]] && kept "${A}1"; say $? "$f shrunk ($s0 to $(mib "${A}1"))"
  $c resize "$A" 1 1000; r=$?; [[ $r == 0 && $(mib "${A}1") -ge 999 && $(inside "${A}1") -gt 900 ]] && kept "${A}1"; say $? "$f grown (to $(mib "${A}1"), $(inside "${A}1") inside)"
  mount "${A}1" $m && touch $m/w && rm $m/w; say $? "$f can be written after"; umount $m
done
# ---- another file system, with the files: there, back, and what must stop it before anything is lost
from=vfat; for f in exfat ntfs ext4 btrfs vfat; do
  $c rebuild "$A" 1 $f KEPT 0 /run/by; r=$?; udevadm settle; [[ $r == 0 && $(lsblk -no FSTYPE,LABEL "${A}1" | xargs) == "$f KEPT" && -d /run/by && -z $(ls -A /run/by) ]] && kept "${A}1"; say $? "$from to $f with every file"; from=$f
done
$c rebuild "$A" 1 exfat KEPT 500 /run/by; r=$?; udevadm settle; [[ $r == 0 && $(mib "${A}1") -le 501 ]] && kept "${A}1"; say $? "and to exFAT in 500 MB"
$c rebuild "$A" 1 ext4 KEPT 0 /run/by; udevadm settle; mount "${A}1" $m; echo x > "$m/a:b"; umount $m; s=$(blkid -o value -s UUID "${A}1")
$c rebuild "$A" 1 exfat NO 0 /run/by; r=$?; [[ $r != 0 && $s == "$(blkid -o value -s UUID "${A}1")" && -z $(ls -A /run/by) ]]; say $? "a name exFAT cannot have stops it, untouched"
mkdir -p /run/tiny; mount -t tmpfs -o size=20m t /run/tiny
mount "${A}1" $m; rm "$m/a:b"; umount $m; $c rebuild "$A" 1 exfat NO 0 /run/tiny; r=$?; [[ $r != 0 && $s == "$(blkid -o value -s UUID "${A}1")" ]] && kept "${A}1"; say $? "no room for the copy stops it, untouched"
# ---- safes
$c pformat "$A" 1 ext4 SAFE pass=secret; udevadm settle; [[ $(lsblk -dno FSTYPE "${A}1") == crypto_LUKS ]] && cryptsetup open --test-passphrase "${A}1" - <<< secret 2>/dev/null || echo -n secret | cryptsetup open --test-passphrase "${A}1" -; say $? "encrypted with the word given"
$c remove "$A" 1; [[ $? != 0 && -b ${A}1 ]]; say $? "from then on it is refused as any other safe"
$c remove "$A" 1 freed=1; r=$?; udevadm settle; [[ $r == 0 && ! -b ${A}1 ]]; say $? "unless it is let go by hand, open and all"
$c surface "$D"; say $? "every block of a disk read"
$c capacity "$D"; say $? "written all over and read back"
fi
[[ $bad == 0 ]] && echo "disks-vm: ok"
S
sed -i "s#BUILD#$build#; s#HALF#$part#" "$t/in.sh"
if [[ -n ${2:-} ]]; then sed -i -e "/^EXTRA$/{r $2" -e 'd}' "$t/in.sh"; else sed -i '/^EXTRA$/d' "$t/in.sh"; fi
sed -i "s#BARCH_IN#$t/in.sh#" "$t/init.c"
# the folder is on /tmp, which the machine covers with its own: the script goes in by the shared files' other name
mkdir -p "$build/disks-vm$part"; cp "$t/in.sh" "$build/disks-vm$part/in.sh"; sed -i "s#$t/in.sh#$build/disks-vm$part/in.sh#" "$t/init.c"
gcc -static -O1 -Wall -o "$t/i/init" "$t/init.c"
: > "$t/i/m/list"
for m in 9p 9pnet_virtio overlay; do modprobe -S "$k" --show-depends "$m"; done | awk '$1=="insmod" && !s[$2]++ {print $2}' | while read -r f; do cp "$f" "$t/i/m/"; echo "/m/${f##*/}" >> "$t/i/m/list"; done
(cd "$t/i" && find . | cpio -o -H newc --quiet) > "$t/initrd"
n=0; for s in 1400M 64M 64M 16M; do truncate -s "$s" "$t/$n.img"; n=$((n+1)); done
truncate -s 64M "$t/in.img"
# usb-storage calls every disk "QEMU HARDDISK": the names come through scsi-hd behind usb-bot
drives=(); n=0
for d in ALPHA BETA GAMMA DELTA; do drives+=(-drive "if=none,id=d$n,format=raw,file=$t/$n.img" -device "usb-bot,bus=x.0,id=b$n" -device "scsi-hd,bus=b$n.0,drive=d$n,removable=on,product=$d,serial=S$n"); n=$((n+1)); done
timeout "${LIMIT:-300}" qemu-system-x86_64 -enable-kvm -cpu host -smp 4 -m 4G -nodefaults -no-user-config -display none -serial stdio -no-reboot \
  -kernel "/usr/lib/modules/$k/vmlinuz" -initrd "$t/initrd" -append "console=ttyS0 quiet loglevel=2 panic=-1" \
  -fsdev local,id=h,path=/,security_model=none,readonly=on,multidevs=remap -device virtio-9p-pci,fsdev=h,mount_tag=host \
  -device qemu-xhci,id=x "${drives[@]}" -drive "if=none,id=v,format=raw,file=$t/in.img" -device virtio-blk-pci,drive=v </dev/null | tr -d '\r' | tee "$build/disks-vm$part/log"
grep -q "^disks-vm: ok$" "$build/disks-vm$part/log"
