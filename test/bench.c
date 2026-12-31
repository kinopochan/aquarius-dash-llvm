// bench.c -DB=n: one small workload each, for the clocks on the RTL.
#include "rt.h"
#define NI __attribute__((noinline))
static u32 seed = 1; static u32 rnd(void) { return seed = seed * 1103515245u + 12345u; }
static u32 fb(float f) { union { float f; u32 u; } v; v.f = f; return v.u; }
#if B == 1 // rotates by a variable, xor and add, as in ChaCha or RC5
NI u32 rot(u32 v, u32 n) { return v << (n & 31) | v >> (-n & 31); }
void test(void) { u32 a = 1, b = 2; for (int i = 0; i < 3000; i++) { a = (a ^ b); a = (a << (b & 31) | a >> (-b & 31)) + i; b = (b ^ a); b = (b << (a & 31) | b >> (-a & 31)) + 7; } rt_kv("rotate", a ^ b); }
#elif B == 2 // divisions, printing in decimal
NI int dec(char *p, u32 v) { char t[12]; int n = 0, i = 0; do t[n++] = '0' + v % 10; while (v /= 10); while (n) p[i++] = t[--n]; return i; }
void test(void) { char s[12]; u32 h = 0; for (int i = 0; i < 500; i++) { int n = dec(s, rnd() >> (i & 15)); for (int k = 0; k < n; k++) h = h * 31 + s[k]; } rt_kv("decimal", h); }
#elif B == 3 // shifts by a variable: a bit reader
NI u32 bits(const u32 *p, u32 *pos, u32 n) { u32 i = *pos >> 5, o = *pos & 31, v = p[i] << o; if (o + n > 32) v |= p[i + 1] >> (32 - o); *pos += n; return v >> (32 - n); }
void test(void) { static u32 d[256]; for (int i = 0; i < 256; i++) d[i] = rnd(); u32 pos = 0, h = 0; for (int i = 0; pos < 7900; i++) h = h * 31 + bits(d, &pos, 1 + i % 13); rt_kv("bits", h); }
#elif B == 4 // blending of 16-bit pixels
NI void blend(u16 *d, const u16 *s, int n, int a) { for (int i = 0; i < n; i++) { u32 x = d[i], y = s[i]; u32 r = ((x >> 11) * (32 - a) + (y >> 11) * a) >> 5, g = ((x >> 5 & 63) * (32 - a) + (y >> 5 & 63) * a) >> 5, b = ((x & 31) * (32 - a) + (y & 31) * a) >> 5; d[i] = r << 11 | g << 5 | b; } }
void test(void) { static u16 p[512], q[512]; for (int i = 0; i < 512; i++) p[i] = rnd() >> 8, q[i] = rnd() >> 9; for (int k = 0; k < 6; k++) blend(p, q, 512, k * 5); u32 h = 0; for (int i = 0; i < 512; i++) h = h * 31 + p[i]; rt_kv("blend", h); }
#elif B == 5 // sorting
NI void sort(s32 *a, int l, int r) { while (l < r) { s32 p = a[(l + r) >> 1]; int i = l, j = r; while (i <= j) { while (a[i] < p) i++; while (a[j] > p) j--; if (i <= j) { s32 t = a[i]; a[i++] = a[j]; a[j--] = t; } } sort(a, l, j); l = i; } }
void test(void) { static s32 a[1024]; for (int i = 0; i < 1024; i++) a[i] = rnd(); sort(a, 0, 1023); u32 h = 0; for (int i = 0; i < 1024; i++) h = h * 31 + a[i]; rt_kv("sort", h); }
#elif B == 6 // float: products of 4x4 matrices
NI void mul(float r[4][4], float a[4][4], float b[4][4]) { for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { float s = 0; for (int k = 0; k < 4; k++) s += a[i][k] * b[k][j]; r[i][j] = s; } }
void test(void) { float a[4][4], b[4][4], r[4][4]; for (int i = 0; i < 16; i++) (&a[0][0])[i] = i * 0.0625f, (&b[0][0])[i] = (15 - i) * 0.0625f; for (int k = 0; k < 30; k++) { mul(r, a, b); mul(a, r, b); a[k & 3][0] = 0.5f; } u32 h = 0; for (int i = 0; i < 16; i++) h = h * 31 + fb((&a[0][0])[i]); rt_kv("matrix", h); }
#elif B == 7 // float: Mandelbrot set
void test(void) { u32 h = 0; for (int y = 0; y < 12; y++) for (int x = 0; x < 16; x++) { float cr = x * 0.2f - 2.2f, ci = y * 0.2f - 1.2f, zr = 0, zi = 0; int n = 0; while (n < 40 && zr * zr + zi * zi < 4.0f) { float t = zr * zr - zi * zi + cr; zi = 2 * zr * zi + ci; zr = t; n++; } h = h * 31 + n; } rt_kv("mandel", h); }
#elif B == 8 // float: a sphere, square roots, divisions, comparisons
void test(void) { u32 h = 0; for (int y = -12; y < 12; y++) for (int x = -12; x < 12; x++) { float dx = x * 0.05f, dy = y * 0.05f, l = 1.0f / __builtin_sqrtf(dx * dx + dy * dy + 1.0f); dx *= l; dy *= l; float b = 3.0f * l, d = b * b - 8.0f; if (d > 0) { float t = b - __builtin_sqrtf(d); float nz = t * l - 3.0f; h = h * 31 + (s32)(-nz * 255.0f + dx * t * 10.0f); } } rt_kv("sphere", h); }
#endif
