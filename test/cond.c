// Conditional updates: "if (c) x op= v;", which the optimizer turns into
// "x op= c ? v : nothing" and SHSelectToBranch back into a branch.
#include "rt.h"
#define NI __attribute__((noinline))
#define OP(name, T, op) NI T name(T x, T v, s32 a, s32 b) { if (a < b) x op v; return x; } \
  NI T name##_n(T x, T v, s32 a, s32 b) { T k = a < b ? v : 0; T r = x; if (!(a < b)) r op v; return r ^ k; }
OP(add32, u32, +=) OP(sub32, u32, -=) OP(xor32, u32, ^=) OP(or32, u32, |=) OP(and32, u32, &=) OP(mul32, u32, *=)
OP(add64, u64, +=) OP(sub64, u64, -=) OP(xor64, u64, ^=) OP(add16, u16, +=) OP(sub8, u8, -=)
NI u32 shift(u32 x, u32 n, s32 a) { return x << (a > 3 ? n & 31 : 0); }
NI s32 sar(s32 x, u32 n, s32 a) { return x >> (a > 3 ? 0 : n & 31); }
NI u32 divi(u32 x, u32 d, s32 a) { return x / (a > 3 ? d : 1); }
NI u32 two(u32 x, u32 y, u32 v, u32 w, s32 a) { x += a < 5 ? v : 0; y -= a < 5 ? 0 : w; return x * 3 + y; }
NI u32 chain(u32 x, u32 v, u32 w, s32 a) { x += a < 5 ? v : 0; x ^= a < 5 ? w : 0; x += a < 9 ? 0 : v; return x; }
NI u32 keep(u32 x, u32 v, u32 w, s32 a) { u32 q = a < 5 ? v : w; x += a < 5 ? w : 0; return x ^ q; }
NI u32 sunk(u32 x, u32 v, u32 w, s32 a) { x += a < 5 ? (v * w ^ v >> 3) : 0; return x; }
NI u32 loop(const s32 *p, int n, u32 v) { u32 s = 0, c = 0, m = 0; for (int i = 0; i < n; i++) { if (p[i] > 10) s += p[i], c += 3; if (p[i] < -5) m ^= v + i, s -= v; } return s * 31 + c * 7 + m; }
NI float ff(float x, float v, s32 a) { if (a > 3) x += v; return x; }
NI float fs(float x, float v, s32 a) { return x - (a > 3 ? v : 0.0f); }
NI u32 same(u32 v, s32 a) { u32 k = a > 3 ? v : 0; return k + k; }
void test(void) {
  static const u32 V[] = { 0, 1, 5, 31, 0x80000000u, 0x7fffffff, 0xfffffffeu, 0x12345678 };
  static const s32 P[] = { 4, 11, -6, 0, 100, -5, 10, 77, -1000, 12 };
  u32 h = 0;
#define H(e) h = h * 31 + (u32)(e)
#define B(f) for (int i = 0; i < 8; i++) for (int j = 0; j < 8; j++) for (int c = 0; c < 3; c++) { H(f(V[i], V[j], c, 1)); H(f##_n(V[i], V[j], c, 1)); } rt_kv(#f, h)
#define B64(f) for (int i = 0; i < 8; i++) for (int j = 0; j < 8; j++) for (int c = 0; c < 3; c++) { u64 r = f((u64)V[i] << 17 | V[j], (u64)V[j] << 20 | V[i], c, 1); H(r); H(r >> 32); r = f##_n(V[i], (u64)V[j] << 9, c, 1); H(r); H(r >> 32); } rt_kv(#f, h)
  B(add32); B(sub32); B(xor32); B(or32); B(and32); B(mul32); B64(add64); B64(sub64); B64(xor64); B(add16); B(sub8);
  for (int i = 0; i < 8; i++) for (int j = 0; j < 8; j++) for (int a = 2; a < 11; a++) {
    H(shift(V[i], V[j], a)); H(sar(V[i], V[j], a)); H(divi(V[i], V[j] | 1, a)); H(two(V[i], V[j], 7, V[i] ^ 9, a));
    H(chain(V[i], V[j], 0x55, a)); H(keep(V[i], V[j], 99, a)); H(sunk(V[i], V[j], V[i] + 3, a)); H(same(V[j], a)); }
  rt_kv("mixed", h);
  for (int n = 0; n <= 10; n++) H(loop(P, n, V[n & 7])); rt_kv("loop", h);
  static const float F[] = { 0.0f, -0.0f, 1.5f, -3.25f, 1e20f };
  for (int i = 0; i < 5; i++) for (int j = 0; j < 5; j++) for (int a = 3; a < 5; a++) { union { float f; u32 u; } q; q.f = ff(F[i], F[j], a); H(q.u); q.f = fs(F[i], F[j], a); H(q.u); }
  rt_kv("float", h);
}
