#!/bin/bash
# link.sh out.elf objs...
out=$1; shift; H=${HOBICOM_SDK:-~/hobicom-sdk}; D=$(dirname "$(readlink -f "$0")")
[ -f $D/rt.o ] || $D/cc.sh gcc $D/rt.o $D/rt.c -O2
exec sh-elf-gcc -m2 -mb -nostdlib -Wl,--no-warn-rwx-segments -T $H/ddr3.ld -o $out $H/crt0_ddr3.S ${HW-$H/fpu_hw.S $H/div_hw.S} $D/rt.o "$@" $SYNC -lgcc
