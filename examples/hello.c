// Ordinary C which becomes the instructions of Aquarius': see hello.dis after ./hbclang.sh hello examples/hello.c
//   ふつうの C が Aquarius' で足した命令になる例。HOBICOM_FPU=direct を付けると float も FPU を直接使う
#include <stdint.h>
#include "iocs.h"

__attribute__((noinline)) uint32_t rotate(uint32_t x, unsigned n) { return x << (n & 31) | x >> (-n & 31); } // rotlv
__attribute__((noinline)) uint32_t digits(uint32_t x) { uint32_t s = 0; while (x) { s += x % 10; x /= 10; } return s; } // divu
__attribute__((noinline)) float mix(float a, float b, float t) { return a + (b - a) * t; } // fsub, fmadd

static void put(const char *name, uint32_t v)
{
    iocs_puts(name);
    for (int i = 28; i >= 0; i -= 4) iocs_putc("0123456789ABCDEF"[v >> i & 15]);
    iocs_putc('\n');
}

int main(void)
{
    volatile uint32_t x = 0x12345678; volatile unsigned n = 12; volatile float f = 3.0f;
    iocs_puts("\nHELLO FROM CLANG\n");
    put("ROTATE ", rotate(x, n));           // 45678123
    put("DIGITS ", digits(x));              // 0000002D
    put("MIX    ", (uint32_t)mix(1.0f, f, 0.5f)); // 00000002
    for (;;) { }
}
