#!/bin/bash
# cc.sh gcc|clang out.o src [flags]; link.sh is below
kind=$1 out=$2 src=$3; shift 3
C="-ffreestanding -fno-builtin -w -I $(dirname "$(readlink -f "$0")")"
case $kind in
gcc) exec sh-elf-gcc -m2 -mb $C -c -o $out $src "$@";;
clang) exec ${HOBICOM_CLANG:-$(dirname "$(readlink -f "$0")")/../llvm-project/build/bin/clang} --target=sh-elf $C -c -o $out $src "$@";;
esac
