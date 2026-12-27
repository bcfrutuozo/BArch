#!/usr/bin/env bash
# The copy engine on real disks: tests/engine.sh <engine_cli> [work folder] [second folder, on another disk]
# Makes its own folders inside those two and removes only them. BARCH_BIG=<MB> sets the big file's size,
# BARCH_MANY and BARCH_SMALL how many small ones (a slow stick wants few).
set -uo pipefail
cli=$(realpath "$1") a=${2:-$(mktemp -d)} b=${3:-}
A=$(mktemp -d "$a/engine-test.XXXXXX") || exit 1
if [[ -n $b ]]; then B=$(mktemp -d "$b/engine-test.XXXXXX") || exit 1; else mkdir "$A/other"; B=$A/other; fi
[[ $# -lt 2 ]] && trap 'chmod -R u+rwX "$a"; rm -rf "$a"' EXIT || trap 'chmod -R u+rwX "$A" "$B" 2>/dev/null; rm -rf "$A" "$B"' EXIT
bad=0 n=0
ok() { n=$((n + 1)); if ! eval "$2"; then bad=$((bad + 1)); echo "FAIL: $1"; [[ -s $A.out ]] && sed 's/^/      /' "$A.out" | tail -5; fi; }
run() { "$cli" "$@" >"$A.out" 2>&1; code=$?; [[ $code -gt 100 ]] && { echo "CRASH $code: $*"; tail -20 "$A.out"; bad=$((bad + 1)); }; return 0; }
trap 'rm -f "$A.out"' RETURN
kind() { stat -f -c %T "$1"; }
plain=0; case $(kind "$B") in msdos|cifs|smb2|ntfs*|ufsd|UNKNOWN*) plain=1 ;; esac          # no links, permissions of their own
plainA=0; case $(kind "$A") in msdos|cifs|smb2|ntfs*|ufsd|UNKNOWN*) plainA=1 ;; esac
((plainA)) && plain=1
list() { (cd "$1" && if ((plain)); then find . -type f -printf '%p %s\n' -o -type d -printf '%p d\n'; else find . \( -type f -printf '%p %s %m %T@\n' \) -o \( -type l -printf '%p -> %l\n' \) -o -printf '%p %y %m %T@\n'; fi | sort); }
same() { diff <(list "$1") <(list "$2") >"$A.out" && (cd "$1" && find . -type f -print0 | sort -z | xargs -0 -r -n1 -P8 sh -c 'cmp -s "$0" "$1/$0" || echo "differs $0"' 2>/dev/null; true) >/dev/null &&
  [[ $(cd "$1" && find . -type f -print0 | sort -z | xargs -0 -r md5sum | md5sum) == "$(cd "$2" && find . -type f -print0 | sort -z | xargs -0 -r md5sum | md5sum)" ]]; }
leftovers() { [[ -z $(find "$A" "$B" -name '.~barch-*') ]]; }
fresh() { chmod -R u+rwX "$A" "$B" 2>/dev/null; rm -rf "${A:?}"/* "${B:?}"/* 2>/dev/null; mkdir -p "$A/src" "$B/dst"; [[ -d $A/other || -n $b ]] || mkdir -p "$B"; mkdir -p "$B/dst"; }

big=${BARCH_BIG:-300} small=${BARCH_SMALL:-300}
fresh
# ---- one file: empty, one byte, small, big, odd sizes, names of every kind
: >"$A/src/empty"; printf x >"$A/src/one"; head -c 4097 /dev/urandom >"$A/src/page and a bit"
head -c "${big}M" /dev/urandom >"$A/src/big.bin"; head -c 123 /dev/urandom >>"$A/src/big.bin"
echo hi >"$A/src/ação ñ 日本 😀.txt"; echo hi >"$A/src/-rf"; echo hi >"$A/src/.hidden"; echo hi >"$A/src/two  spaces"; echo q >"$A/src/it's (1) & \$HOME #%41"
touch -d '2001-02-03 04:05:06' "$A/src/one"; touch -d '1969-12-01' "$A/src/page and a bit" 2>/dev/null; ((plain)) && touch -d 2005-01-01 "$A/src/page and a bit"
for f in "$A"/src/* "$A/src/.hidden"; do
  run copy "$f" "$B/dst"; ok "one file: ${f##*/}" '[[ $code == 0 ]] && cmp -s "$f" "$B/dst/${f##*/}"'
done
ok "same tree" 'same "$A/src" "$B/dst"  || { [[ $plain == 0 ]] && diff <(list "$A/src" | grep -v "^\. ") <(list "$B/dst" | grep -v "^\. ") >"$A.out"; }'
ok "date kept" '(( $(stat -c %Y "$B/dst/one") - $(stat -c %Y "$A/src/one") <= 2 ))'
# ---- copying again: every name is taken
run copy "$A/src/one" "$B/dst"; ok "skip leaves it" '[[ $(cat "$B/dst/one") == x && $(ls "$B/dst" | grep -c one) == 1 ]]'
echo new >"$A/src/one"; run copy --choice replace "$A/src/one" "$B/dst"; ok "replace" '[[ $(cat "$B/dst/one") == new ]]'
touch -d '2001-01-01' "$A/src/one"; echo older >"$A/src/one.x"; run copy --choice newer "$A/src/one" "$B/dst"; ok "older does not replace newer" 'grep -q skipped=1 "$A.out"'
run copy --choice both "$A/src/one" "$B/dst"; ok "both" '[[ -f "$B/dst/one (2)" ]]'
run copy --choice both "$A/src/one" "$B/dst"; ok "both, twice" '[[ -f "$B/dst/one (3)" ]]'
cp "$A/src/one" "$A/src/x.tar.gz"; run copy "$A/src/x.tar.gz" "$A/src"; run copy "$A/src/x.tar.gz" "$A/src"
ok "beside itself" '[[ -f "$A/src/x (copy).tar.gz" && -f "$A/src/x (copy 2).tar.gz" ]]'
mkdir "$A/src/d1" "$A/src/d2"; echo 1 >"$A/src/d1/s.txt"; echo 2 >"$A/src/d2/s.txt"
run copy "$A/src/d1/s.txt" "$A/src/d2/s.txt" "$B/dst"; ok "two of the same name" '[[ $(cat "$B/dst/s.txt") == 1 && $(cat "$B/dst/s (2).txt") == 2 ]]'

# ---- a tree: many small files, deep, empty folders, links, permissions, holes, attributes
fresh; T=$A/src/tree; mkdir -p "$T/deep/$(printf 'level/%.0s' {1..40})" "$T/empty/also empty" "$T/many"
python3 - "$T" <<'P'
import os, random, sys
random.seed(7); t = sys.argv[1]
for i in range(int(os.environ.get("BARCH_MANY", 3000))):
    d = f"{t}/many/{i % 37}"; os.makedirs(d, exist_ok=True)
    with open(f"{d}/file {i}.dat", "wb") as f: f.write(random.randbytes(random.choice([0, 1, 100, 4096, 20000, 70000])))
P
echo deep >"$T/deep/$(printf 'level/%.0s' {1..40})end.txt"
truncate -s 200M "$T/holes"; ((plain)) && rm "$T/holes" || { printf middle | dd of="$T/holes" bs=1 seek=104857600 conv=notrunc status=none; }
if ((!plain)); then
  ln -s ../one "$T/link"; ln -s /nowhere "$T/broken"; ln -s . "$T/loop"; echo x >"$T/run.sh"; chmod 751 "$T/run.sh"; echo r >"$T/readonly"; chmod 400 "$T/readonly"
  mkdir "$T/locked"; echo in >"$T/locked/in"; chmod 500 "$T/locked"; setfattr -n user.tag -v blue "$T/run.sh" 2>/dev/null
fi
find "$T/many" -type d -exec touch -d '2010-10-10 10:10:10' {} +
run copy "$T" "$B/dst"; ok "tree copied" '[[ $code == 0 ]] && same "$T" "$B/dst/tree"'
if ((!plain)); then
  ok "holes stay holes" '(( $(stat -c %b "$B/dst/tree/holes") < 4096 ))'
  ok "attribute" '[[ $(getfattr --only-values -n user.tag "$T/run.sh" 2>/dev/null) == "$(getfattr --only-values -n user.tag "$B/dst/tree/run.sh" 2>/dev/null)" ]]'
fi
run copy "$T" "$B/dst"; ok "again, all skipped" 'grep -q "done=0" "$A.out" && same "$T" "$B/dst/tree"'
rm -rf "$B/dst/tree/many/3"; echo mine >"$B/dst/tree/extra"; run copy "$T" "$B/dst"; ok "merge brings what is missing, keeps the rest" '[[ -d $B/dst/tree/many/3 && $(cat "$B/dst/tree/extra") == mine ]] && rm "$B/dst/tree/extra"'
run copy "$T" "$T/many"; ok "not inside itself" '[[ $code == 2 && ! -e $T/many/tree ]]'
# undo
run copy --undo "$T" "$B"; ok "undo a copy" '[[ ! -e $B/tree && -d $T/many ]]'
# move and back
cp -a "$T" "$A/keep" 2>/dev/null
run move "$T" "$B"; ok "tree moved" '[[ $code == 0 && ! -e $T ]] && same "$A/keep" "$B/tree"'
run move --undo "$B/tree" "$A/src"; ok "undo a move" '[[ ! -e $T ]] && same "$A/keep" "$B/tree"'
run move "$B/tree" "$A/src"; ok "moved back" 'same "$A/keep" "$T" && [[ ! -e $B/tree ]]'
# a move over a folder that has part of it: what is taken stays at the source
mkdir -p "$B/tree/many/1"; f=$(ls "$T/many/1" | head -1); echo other >"$B/tree/many/1/$f"
run move "$T" "$B"; ok "move merges, the skipped one stays" '[[ -f $T/many/1/$f && $(cat "$B/tree/many/1/$f") == other && $(find "$T" -type f | wc -l) == 1 ]]'
ok "no leftovers" leftovers

# ---- cancel and pause half way, with a source that must be intact
fresh; head -c "${big}M" /dev/urandom >"$A/src/big"; cp "$A/src/big" "$A/keep"; mkdir "$A/src/t"; cp "$A/src/big" "$A/src/t/x"
for ms in 1 30 120; do
  run move --cancel $ms "$A/src/big" "$A/src/t" "$B/dst"
  ok "cancelled at $ms ms: nothing lost" '{ cmp -s "$A/src/big" "$A/keep" || cmp -s "$B/dst/big" "$A/keep"; } && { cmp -s "$A/src/t/x" "$A/keep" || cmp -s "$B/dst/t/x" "$A/keep"; }'
  ok "cancelled: no half file" '{ [[ ! -e $B/dst/big ]] || cmp -s "$B/dst/big" "$A/keep"; } && { [[ ! -e $B/dst/t/x ]] || cmp -s "$B/dst/t/x" "$A/keep"; } && leftovers'
  rm -rf "$A/src" "$B/dst"; mkdir -p "$A/src/t" "$B/dst"; cp "$A/keep" "$A/src/big"; cp "$A/keep" "$A/src/t/x"
done
run copy --pause 20 "$A/src/big" "$B/dst"; ok "paused and gone on" '[[ $code == 0 ]] && cmp -s "$A/keep" "$B/dst/big"'

# ---- killed half way, then gone on with
for what in copy move; do for ms in 0.02 0.06 0.15; do
  rm -rf "$A/src" "$B/dst" "$A/journal"; mkdir -p "$A/src/t" "$B/dst"; for i in 1 2 3; do cp "$A/keep" "$A/src/t/$i"; done; for i in $(seq "$small"); do echo "$i" >"$A/src/t/s$i"; done
  "$cli" $what --journal "$A/journal" "$A/src/t" "$B/dst" >/dev/null 2>&1 & p=$!; sleep $ms; kill -9 $p 2>/dev/null; wait $p 2>/dev/null
  ok "killed $what at $ms: nothing half under its name" '! for i in 1 2 3; do [[ ! -e $B/dst/t/$i ]] || cmp -s "$B/dst/t/$i" "$A/keep" || echo half; done | grep -q half'
  if [[ -n $(ls "$A/journal" 2>/dev/null) ]]; then
    run continue "$A/journal"; ok "continued $what" '[[ $code == 0 ]] && leftovers && [[ -z $(ls "$A/journal") ]]'
  fi
  if [[ -d $B/dst/t ]]; then ok "whole after $what" '[[ $(ls "$B/dst/t" | wc -l) == $((small + 3)) ]] && cmp -s "$B/dst/t/3" "$A/keep" && cmp -s "$B/dst/t/1" "$A/keep" && [[ $(cat "$B/dst/t/s$small") == "$small" ]]'
    [[ $what == move ]] && ok "source gone after move" '[[ ! -e $A/src/t ]]'; fi
done; done

# ---- things that refuse
fresh; echo x >"$A/src/f"; mkdir "$A/src/dir"; mkdir "$B/dst/f"; echo x >"$B/dst/dir"
run copy --choice replace "$A/src/f" "$A/src/dir" "$B/dst"; ok "a file never replaces a folder, nor the other way" '[[ -d $B/dst/f && -f $B/dst/dir ]]'
run copy --choice both "$A/src/f" "$A/src/dir" "$B/dst"; ok "but both can stay" '[[ -f "$B/dst/f (2)" && -d "$B/dst/dir (2)" ]]'
run copy "$A/src/nothing" "$B/dst"; ok "gone source" '[[ $code == 2 ]]'
run copy "$A/src/f" "$B/not there"; ok "gone folder" '[[ $code == 2 ]]'
run move "$A/src/f" "$A/src"; ok "move to where it is" '[[ -f $A/src/f ]]'
if ((!plain)); then
  mkfifo "$A/src/pipe"; run copy "$A/src/pipe" "$A/src/f" "$B/dst"; ok "a pipe is told, not read" '[[ $code == 1 ]] && grep -q pipe "$A.out"'
  if ((EUID != 0)); then
    echo s >"$A/src/secret"; chmod 000 "$A/src/secret"; run copy "$A/src/secret" "$A/src/f" "$B/dst"; ok "unreadable is told" '[[ $code == 1 && ! -e $B/dst/secret ]]'
    run move "$A/src/secret" "$B/dst"; ok "unreadable is never lost" '[[ -e $A/src/secret || -e $B/dst/secret ]]'
    mkdir "$B/shut"; chmod 500 "$B/shut"; run copy "$A/src/f" "$B/shut"; ok "folder that does not let" '[[ $code == 2 ]]'
    mkdir "$A/src/shut"; echo k >"$A/src/shut/k"; chmod 500 "$A/src/shut"; run move "$A/src/shut/k" "$B/dst"; ok "source that does not let go" '[[ $code == 2 && -f $A/src/shut/k && ! -e $B/dst/k ]]'
  fi
fi
ok "no leftovers at the end" leftovers

# ---- a full disk, in a disk of memory of its own
if [[ -z $b ]] && unshare -Urm true 2>/dev/null; then
  fresh; mkdir "$A/small"; head -c 5M /dev/urandom >"$A/src/1"; cp "$A/src/1" "$A/src/2"; mkdir "$A/src/holes"
  # shellcheck disable=SC2016
  unshare -Urm bash -c 'cli=$1 A=$2; mount -t tmpfs -o size=8M t "$A/small" || exit 9
    "$cli" copy "$A/src/1" "$A/src/2" "$A/small" | grep -q "not enough room" || echo "FAIL: full disk not foreseen"
    [[ -z $(ls -A "$A/small") ]] || echo "FAIL: something was written"
    head -c 4M /dev/urandom >"$A/small/other"
    (sleep 0.3; cat /dev/zero >"$A/small/filler" 2>/dev/null) & "$cli" copy "$A/src/1" "$A/small" >"$A/o"; wait
    [[ ! -e $A/small/1 ]] || cmp -s "$A/small/1" "$A/src/1" || echo "FAIL: a half file on a full disk"
    rm -f "$A/small"/*; mkdir "$A/small/in"; truncate -s 7M "$A/small/in/z"; head -c 7M /dev/zero >"$A/small/in/z"
    mount -t tmpfs -o size=6M,nr_inodes=5 u "$A/src/holes"; for i in 1 2 3 4 5 6 7 8; do echo $i >"$A/src/f$i"; done
    "$cli" move "$A"/src/f? "$A/src/holes" >"$A/o"; grep -q "stopped: The disk is full" "$A/o" || { echo "FAIL: did not stop when full"; cat "$A/o"; }
    for i in 1 2 3 4 5 6 7 8; do [[ -f $A/src/f$i || -f $A/src/holes/f$i ]] || echo "FAIL: f$i was lost"; done
    [[ -z $(find "$A/src/holes" -name ".~barch*") ]] || echo "FAIL: pieces left"
    "$cli" move "$A/src/holes" "$A/small" | grep -q "disk is mounted" || echo "FAIL: moved a mounted disk"
    mkdir "$A/src/w"; mkdir "$A/src/w/m"; mount -t tmpfs v "$A/src/w/m"; echo keep >"$A/src/w/m/k"; echo a >"$A/src/w/a"; rm -rf "$A/small/in"
    "$cli" move "$A/src/w" "$A/small" >"$A/o"; [[ -f $A/src/w/m/k ]] || echo "FAIL: emptied a disk mounted inside"' _ "$cli" "$A" >"$A.full" 2>&1
  n=$((n + 1)); [[ -s $A.full ]] && { bad=$((bad + 1)); cat "$A.full"; }; rm -f "$A.full"
fi
rm -f "$A.out"
echo "engine on $(kind "$A") -> $(kind "$B"): $n checks, $bad failed"
exit $((bad > 0))
