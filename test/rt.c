// Always built with sh-elf-gcc: the known side of every test.
#include "rt.h"
#define R(a) (*(volatile u32 *)(a))
void rt_putc(int c) { while (!(R(0x020000A4) & 1)) {} R(0x020000A0) = (u32)c & 255; }
void rt_puts(const char *s) { while (*s) rt_putc(*s++); }
void rt_hex(u32 v) { for (int i = 28; i >= 0; i -= 4) rt_putc("0123456789abcdef"[(v >> i) & 15]); }
void rt_kv(const char *n, u32 v) { rt_puts(n); rt_putc('='); rt_hex(v); rt_putc('\n'); }
void rt_kv64(const char *n, u64 v) { rt_puts(n); rt_putc('='); rt_hex(v >> 32); rt_hex((u32)v); rt_putc('\n'); }
void test(void);
void *memcpy(void *d, const void *s, unsigned long n) { char *a = d; const char *b = s; while (n--) { *a++ = *b++; __asm__ volatile(""); } return d; }
void *memmove(void *d, const void *s, unsigned long n) { char *a = d; const char *b = s; if (a < b) while (n--) { *a++ = *b++; __asm__ volatile(""); } else while (n--) { a[n] = b[n]; __asm__ volatile(""); } return d; }
void *memset(void *d, int c, unsigned long n) { char *a = d; while (n--) { *a++ = c; __asm__ volatile(""); } return d; }
int memcmp(const void *x, const void *y, unsigned long n) { const u8 *a = x, *b = y; for (; n--; a++, b++) if (*a != *b) return *a - *b; return 0; }
unsigned long strlen(const char *s) { const char *p = s; while (*p) { p++; __asm__ volatile(""); } return p - s; }
int main(void) { rt_puts("@BEGIN\n"); test(); rt_puts("@END\n"); for (;;) {} }
