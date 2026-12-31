#!/bin/bash
# run.sh OUTDIR [FUZZ_COUNT] -- the test programs with 12 sets of options, then random programs (100), all on QEMU against sh-elf-gcc
#   試験をまとめて走らせる。OUTDIR の中身は消える。hobicom-sdk と、組んである hobicom-qemu が要る
D=$(dirname "$(readlink -f "$0")"); O=$(realpath -m "${1:?usage: run.sh OUTDIR [FUZZ_COUNT]}"); export D O; mkdir -p "$O"
"$D/cc.sh" gcc "$D/rt.o" "$D/rt.c" -O2 && "$D/cc.sh" gcc "$D/sync.o" "$D/sync.c" -O2 || exit 1
one() { p=$1 n=$2; shift 2; e=$O/$p/$n; ("$D/cc.sh" clang "$e.o" "$D/${p%_hw}.c" "$@" -mllvm -verify-machineinstrs && "$D/link.sh" "$e.elf" "$e.o") > "$e.log" 2>&1 || echo "FAIL $p $*"; }
export -f one; export SYNC=$D/sync.o; bad=0
for p in basic big cond misc fpu cond_hw fpu_hw; do
  rm -rf "${O:?}/$p"; mkdir -p "$O/$p"; f=; [ $p != "${p%_hw}" ] && f="-mhobicom-fpu -ffp-contract=off"
  "$D/cc.sh" gcc "$O/$p/gcc.o" "$D/${p%_hw}.c" -O2 && "$D/link.sh" "$O/$p/gcc.elf" "$O/$p/gcc.o" 2> /dev/null || exit 1
  for m in sh2 aquarius-dash; do for l in 0 1 2 3 s z; do echo "$p $m-O$l $f -mcpu=$m -O$l"; done; done | xargs -P "${JOBS:-12}" -L1 bash -c 'one "$@"' _
  "$D/run.py" "$O/$p"/*.elf; s=0; for x in "$O/$p"/*-O?.out; do cmp -s "$x" "$O/$p/gcc.out" && s=$((s+1)); done
  echo "$p: $s of 12 the same as gcc"; [ $s = 12 ] || bad=1
done
unset SYNC; "$D/fuzz.sh" 1 "${2:-100}" "$O/fuzz" | tee "$O/fuzz.txt"; grep -q 'different 0$' "$O/fuzz.txt" || bad=1; grep -q '^CLANG' "$O/fuzz.txt" && bad=1
[ $bad = 0 ] && echo OK; exit $bad
