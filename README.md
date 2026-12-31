# aquarius-dash-llvm

Clang and LLVM for the SH-2 and for [Aquarius'](https://github.com/kinopochan/aquarius-dash) (aquarius-dash).
The SuperH backend was written from scratch; clang and lld know the target too.

[Aquarius](https://opencores.org/projects/aquarius) is an SH-2 compatible CPU core by Thorn Aitch, published on OpenCores.
Aquarius', with the prime, is our modified version of it. The extra instructions are in Aquarius' only, not in the original.

SH-2 と [Aquarius'](https://github.com/kinopochan/aquarius-dash) (aquarius-dash) のための Clang / LLVM です。SuperH のバックエンドを新しく書きました。
[Aquarius](https://opencores.org/projects/aquarius) は Thorn Aitch さんが OpenCores で公開している SH-2 互換の CPU コアで、それに手を入れて命令を足したのが Aquarius' (ダッシュ付き) です。([日本語の説明](#日本語))

This repository holds only what we added. `build.sh` fetches the exact upstream LLVM commit and puts it together.

| | |
|---|---|
| `src/` | New files, laid out as in the LLVM tree. The backend is `src/llvm/lib/Target/SH/` |
| `llvm.patch` | Changes to existing LLVM files |
| `hbclang.sh` | Builds a program for the [hobicom](https://github.com/kinopochan/hobicom-sdk), the home-made computer around this CPU |
| `release.sh` | Makes the archive for Releases |
| `test/` | Test programs and random programs, checked against `sh-elf-gcc` on QEMU |

Base: LLVM 23 development, commit `3b63f045b9a994e275d8fd186f2de96939c38378` (2026-06-12).

## Get the built compiler

For x86-64 Linux with glibc 2.38 or later (Ubuntu 24.04 and WSL2 with it are fine), take the archive from
[Releases](https://github.com/kinopochan/aquarius-dash-llvm/releases). Linking needs `gcc-sh-elf` and `binutils-sh-elf`
(Debian and Ubuntu have them). Nothing is installed; delete the directory to remove it.

    tar xf aquarius-dash-llvm-*-linux-x86_64.tar.xz
    cd aquarius-dash-llvm-*-linux-x86_64
    bin/clang --target=sh-elf -mcpu=aquarius-dash -O2 -ffreestanding -c foo.c

`hbclang.sh` works there too (see below).

## Build and try

You need git, CMake, Ninja, Python 3 and a C++ compiler, and `gcc-sh-elf` with `binutils-sh-elf` (Debian and Ubuntu have them):
clang calls `sh-elf-gcc` to link, and libgcc comes from there.

    ./build.sh
    llvm-project/build/bin/clang --target=sh-elf -mcpu=aquarius-dash -O2 -ffreestanding -c foo.c

Big endian only. The ABI is that of `sh-elf-gcc -m2 -mb`, so objects of both compilers can be linked together.

For the hobicom, with its SDK:

    git clone https://github.com/kinopochan/hobicom-sdk ~/hobicom-sdk
    ./hbclang.sh hello examples/hello.c                          # HELLO.SYS
    HOBICOM_FPU=direct ./hbclang.sh hello examples/hello.c       # uses the FPU without calls

## Options

| | |
|---|---|
| `-mcpu=sh2` | Plain SH-2, which is also right for the original Aquarius (the default) |
| `-mcpu=aquarius-dash` | Also what Aquarius' adds: `divu divs` (division), `rotlv rotrv` (rotates by a variable), `shad shld` (shifts by a variable, from the SH-3), `cas.l` (compare and swap, from the J2) |
| `-mdiv -mshad -mrotv -mcas` (`-mno-...`) | The same, one kind at a time |
| `-mhobicom-fpu` | `float` through the registers of the hobicom's FPU, without calls |

Ordinary C is enough to get the added instructions:

| C | |
|---|---|
| `a / b`, `a % b` (one division for both) | `divs` `divu` |
| `a << n`, `a >> n` | `shld` `shad` |
| `x << (n & 31) \| x >> (-n & 31)` | `rotlv` `rotrv` |
| `__atomic_*`, `__sync_*` | `cas.l` |

- `cas.l` is atomic between CPUs only at addresses which do not go through the cache. The compiler cannot know.
- `-mhobicom-fpu` does not lock interrupts. No interrupt handler may use `float`, and an operating system has to save the
  registers of the FPU when it switches tasks.
- `a * b + c` becomes one operation with one rounding, so the last digit can differ from gcc. `-ffp-contract=off` stops that.

## Speed

Clocks on the RTL of the CPU and the FPU, without wait states, `-O2`. gcc is `sh-elf-gcc` 13.2, with calls to a library for the FPU.

| | gcc -m2 | gcc -m3 | clang -mcpu=sh2 | clang -mcpu=aquarius-dash | and -mhobicom-fpu |
|---|---|---|---|---|---|
| rotate by a variable | 231,710 | 78,421 | 297,576 | **42,424** | 42,424 |
| print in decimal | 174,255 | **159,858** | 177,525 | 169,096 | 169,096 |
| read bits | 112,007 | 69,579 | 134,828 | **64,150** | 64,150 |
| blend 16-bit pixels | 236,133 | 201,317 | 201,359 | **176,771** | 176,771 |
| sort | 191,805 | **189,757** | 203,513 | 203,513 | 203,513 |
| float: 4x4 matrices | 268,142 | 268,110 | 241,691 | 241,691 | **105,252** |
| float: Mandelbrot set | 692,905 | 692,794 | 755,214 | 755,214 | **363,028** |
| float: a sphere | 275,642 | 275,964 | 272,945 | 272,945 | **166,136** |

The programs are in `test/bench.c`.

## What is missing

Position independent code, thread-local variables, tests of C++ exceptions, and a scheduler that knows the pipeline.
CORDIC is not used. Only what the SH-2 has: no SH-2A, SH-3 or SH-4.

## Tests

`test/run.sh OUTDIR` needs hobicom-sdk and a built [hobicom-qemu](https://github.com/kinopochan/hobicom-qemu)
(`HOBICOM_SDK`, `HOBICOM_QEMU`; `~/hobicom-sdk` and `~/hobicom-qemu` by default, with QEMU in `qemu/build/`).
`sh-elf-gcc` 13.2 itself is wrong for a few of the random programs, such as 5103 and 5134.

## License

- `src/` and `llvm.patch`: Apache License 2.0 with LLVM Exceptions, the same as LLVM ([LICENSE](LICENSE))
- everything else (`test/`, `examples/`, the scripts): [0BSD](LICENSE-0BSD)

---

## 日本語

組み済みのコンパイラが [Releases](https://github.com/kinopochan/aquarius-dash-llvm/releases) にあります (Ubuntu 24.04 くらい新しい Linux 用。WSL2 でも使えます)。

このリポジトリには、足した分だけを置いています。`build.sh` が LLVM の本家から決まった版を取ってきて、重ねて組みます。リンクには `sh-elf-gcc` を使うので、先に `sudo apt install gcc-sh-elf binutils-sh-elf` で入れてください。使い方は上のとおりです。

- 割り算、可変量のシフトと回転、アトミックは、ふつうに C で書けば Aquarius' で足した命令になります (`-mcpu=aquarius-dash`)。割り算 `divu` `divs` と可変量の回転 `rotlv` `rotrv` は独自の命令、可変量のシフト `shad` `shld` は SH-3、`cas.l` は J2 にある命令です
- `-mcpu=sh2` (既定) なら、足した命令を使いません。素の SH-2 や元の Aquarius 用です
- ABI は `sh-elf-gcc -m2 -mb` と同じで、gcc の `.o` とそのまま混ぜられます
- `-mhobicom-fpu` は、ほびこんの FPU を関数を通さずに直接使います。割り込みは止めないので、割り込みハンドラの中で `float` を使わないでください。タスクを切り替える OS は、FPU のレジスタも退避する必要があります
- `a * b + c` を 1 回の丸めで計算するので、gcc と最後の桁が違うことがあります。`-ffp-contract=off` で揃います
- `-fPIC`、スレッドローカル変数はまだありません。C++ の例外は試していません
