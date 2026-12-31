#!/bin/sh
# hbclang.sh -- hobicom-sdk の build.sh の clang 版 (DDR3 常駐アプリ、HOBICOM.SYS 形式)
#
#   hbclang.sh <出力名> <prog.c|prog.cpp> [追加ソース...]
#   HOBICOM_FPU=direct hbclang.sh ...   FPU を関数呼び出しなしで直接使う (-mhobicom-fpu)。
#                                       割り込みを止めないので、ハンドラの中で float を使わないこと
#                                       (SDK の -DFPU_NOLOCK と同じ約束。fpu_hw.S も止めない版で組む)
#   HOBICOM_OPT="-Oz -DFOO" hbclang.sh ...   最適化や -D、-I (既定は -O2)
#   HOBICOM_CPU=sh2 hbclang.sh ...      Aquarius' で足した命令を使わない (既定は aquarius-dash)
#   HOBICOM_LD=lld hbclang.sh ...       GNU ld の代わりに lld
#   HOBICOM_SDK=/path                   SDK の場所 (既定は ~/hobicom-sdk)
#
# 生成物は build.sh と同じ: 出力名.elf / .map / .dis / 大文字.SYS
# C++ は軽い方 (例外・RTTI・STL なし) だけ。
set -e
HERE="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"
SDK="${HOBICOM_SDK:-$HOME/hobicom-sdk}"
CLANG="$HERE/llvm-project/build/bin/clang"
[ -x "$HERE/bin/clang" ] && CLANG="$HERE/bin/clang"      # 組み済みの配布物
CLANG="${HOBICOM_CLANG:-$CLANG}"
[ $# -ge 2 ] || { sed -n '4,13s/^# *//p' "$0" >&2; exit 1; }
OUT="$1"; shift
SYS=$(echo "$OUT" | tr a-z A-Z).SYS
FLAGS="--target=sh-elf -mcpu=${HOBICOM_CPU:-aquarius-dash} ${HOBICOM_OPT:--O2}"
[ "${HOBICOM_FPU:-}" = direct ] && FLAGS="$FLAGS -mhobicom-fpu -DFPU_NOLOCK"
CXXFLAGS="-fno-exceptions -fno-rtti -fno-threadsafe-statics -nostdinc++ -isystem $SDK/include/cxx -isystem /usr/sh-elf/include"

HW=""; CXXRT=""
for lib in fpu_hw.S div_hw.S; do
    found=""
    for x in "$@"; do [ "$(basename "$x")" = "$lib" ] && found=1; done
    [ -n "$found" ] || HW="$HW $SDK/$lib"
done
for x in "$@"; do
    case "$x" in *.cpp|*.cc|*.cxx) CXXRT="$SDK/lib/cxxrt.cpp" ;; esac
done
for x in "$@"; do [ "$(basename "$x")" = cxxrt.cpp ] && CXXRT=""; done

OBJ="$OUT.obj"; rm -rf "$OBJ"; mkdir -p "$OBJ"
OBJS=""; n=0
for src in "$SDK/crt0_ddr3.S" $HW "$@" $CXXRT; do
    n=$((n + 1)); b=$(basename "$src"); o="$OBJ/$n-${b%.*}.o"; f=""
    case "$src" in *.cpp|*.cc|*.cxx) f="$CXXFLAGS" ;; esac
    "$CLANG" $FLAGS -ffreestanding -Wall -Wextra $f -I "$SDK" -c "$src" -o "$o"
    OBJS="$OBJS $o"
done
if [ "${HOBICOM_LD:-}" = lld ]; then L="-fuse-ld=lld"; else L="-Wl,--no-warn-rwx-segments -Wl,--no-warn-execstack"; fi
"$CLANG" --target=sh-elf -nostdlib $L -T "$SDK/ddr3.ld" -Wl,-Map="$OUT.map" -o "$OUT.elf" $OBJS -lgcc
sh-elf-objdump -d "$OUT.elf" > "$OUT.dis"
# lld の map は形が違うので check_isa.sh では見られない
[ "${HOBICOM_LD:-}" = lld ] || "$SDK/tools/check_isa.sh" "$OUT.elf" "$OUT.map"
rm -f "$SYS"
sh-elf-objcopy -O binary -j .text -j .data "$OUT.elf" "$SYS"
ls -l "$SYS"
