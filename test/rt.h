// Output of the tests: UART1 of the hobicom, -serial stdio of QEMU.
#ifndef RT_H
#define RT_H
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;
typedef signed char s8; typedef short s16; typedef int s32;
typedef unsigned long long u64; typedef long long s64;
#ifdef __cplusplus
extern "C" {
#endif
void rt_putc(int c); void rt_puts(const char *s); void rt_hex(u32 v);
void rt_kv(const char *name, u32 v); void rt_kv64(const char *name, u64 v);
#ifdef __cplusplus
}
#endif
#endif
