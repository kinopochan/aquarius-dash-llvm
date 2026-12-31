#!/bin/bash
# fuzz.sh FROM TO DIR: gcc against clang and against mixtures of both
D=$(dirname "$(readlink -f "$0")"); export D O=${3:?usage: fuzz.sh FROM TO DIR (DIR is emptied)}; mkdir -p "$O"; rm -rf "${O:?}"/*
one() { s=$1; d=$O/$s; python3 $D/gen.py $s $d || exit; cd $d
 F="-I $d -ffp-contract=off"; V="-mllvm -verify-machineinstrs"
 { $D/cc.sh gcc ga.o a.c -O1 $F && $D/cc.sh gcc gb.o b.c -O1 $F ; } 2>gcc.log || { echo "GCC $s $(grep -m1 error gcc.log | cut -c1-150)"; exit; }
 opts=("-O0 -mcpu=sh2" "-O0 -mcpu=aquarius-dash -mhobicom-fpu" "-O2 -mcpu=sh2" "-O2 -mcpu=aquarius-dash" "-O2 -mcpu=aquarius-dash -mhobicom-fpu" "-Os -mcpu=aquarius-dash -mhobicom-fpu" "-O3 -mcpu=aquarius-dash" "-Oz -mcpu=sh2" "-O1 -mcpu=sh2 -mcas")
 k1=$((s%9)) k2=$(((s*5+3)%9))
 for k in $k1 $k2; do for f in a b; do timeout 60 $D/cc.sh clang c$k$f.o $f.c ${opts[$k]} $F $V > c$k$f.log 2>&1 || { echo "CLANG $s ${opts[$k]}: $(grep -m2 -hE 'error:|Assertion|UNREACH|Bad machine' c$k$f.log | cut -c1-200 | tr '\n' ' ')"; }; done; done
 $D/link.sh ref.elf ga.o gb.o; [ -s c${k1}a.o -a -s c${k1}b.o ] && $D/link.sh c1.elf c${k1}a.o c${k1}b.o; [ -s c${k2}a.o ] && $D/link.sh m1.elf c${k2}a.o gb.o;  [ -s c${k2}b.o ] && $D/link.sh m2.elf ga.o c${k2}b.o; echo "$k1 $k2" > opts; }
export -f one
[ -f $D/rt.o ] || $D/link.sh /dev/null 2>/dev/null
seq $1 $2 | xargs -P ${JOBS:-32} -I{} bash -c 'one {}' 2>&1 | grep -E '^(GCC|CLANG)' | sort | head -${HEAD:-30}
cd $O; python3 $D/run.py */*.elf | grep -v '/ref.elf' | head -10
n=0 b=0; for s in $(seq $1 $2); do for x in c1 m1 m2; do [ -f $s/$x.elf ] || continue; grep -q @END $s/ref.out || continue; n=$((n+1)); cmp -s $s/$x.out $s/ref.out || { b=$((b+1)); [ $b -le 12 ] && echo "DIFF $s $x opts $(cat $s/opts): $(diff $s/$x.out $s/ref.out | grep -c '^<') lines, $(diff $s/$x.out $s/ref.out | grep -m1 '^<')"; }; done; done; echo "compared $n, different $b"
