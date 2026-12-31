#include "rt.h"
#define NI __attribute__((noinline))
static u32 b(float f) { union { float f; u32 u; } v; v.f = f; return f != f ? 0x7fc00000u : v.u; }
static u64 bd(double f) { union { double f; u64 u; } v; v.f = f; return f != f ? 0x7ff8000000000000ull : v.u; }
static const float V[] = { 0.0f, -0.0f, 1.0f, -1.0f, 1.5f, 3.1415927f, -2.7182817f, 1e10f, -1e-10f, 1e38f, 3.4e38f, 1.2e-38f, 7.0f, 0.1f, 1e9f, 16777217.0f, __builtin_inff(), -__builtin_inff(), __builtin_nanf("") };
#define N (sizeof V / sizeof *V)
NI float add(float a, float b) { return a + b; }
NI float sub(float a, float b) { return a - b; }
NI float mul(float a, float b) { return a * b; }
NI float dv(float a, float b) { return a / b; }
NI float neg(float a) { return -a; }
NI float fab(float a) { return __builtin_fabsf(a); }
NI float cps(float a, float b) { return __builtin_copysignf(a, b); }
NI float sq(float a) { return __builtin_sqrtf(a); }
NI float fma_(float a, float b, float c) { return __builtin_fmaf(a, b, c); }
NI float fms(float a, float b, float c) { return __builtin_fmaf(a, b, -c); }
NI float fnma(float a, float b, float c) { return __builtin_fmaf(-a, b, c); }
NI int cmps(float a, float b) { return (a < b) | (a <= b) << 1 | (a > b) << 2 | (a >= b) << 3 | (a == b) << 4 | (a != b) << 5 | !(a < b) << 6 | !(a >= b) << 7 | __builtin_isunordered(a, b) << 8 | __builtin_isless(a, b) << 9 | __builtin_islessgreater(a, b) << 10; }
NI int br(float a, float b) { int r = 0; if (a < b) r += 1; if (a <= b) r += 2; if (a > b) r += 4; if (a >= b) r += 8; if (a == b) r += 16; if (a != b) r += 32; if (!(a > b)) r += 64; return r; }
NI float sel(float a, float b) { return a < b ? a : b; }
NI float mx(float a, float b) { return a > b ? a : b; }
NI float i2f(s32 a) { return a; } NI float u2f(u32 a) { return a; }
NI float l2f(s64 a) { return a; } NI float ul2f(u64 a) { return a; }
NI s32 f2i(float a) { return a; } NI u32 f2u(float a) { return a; }
NI s64 f2l(float a) { return a; } NI u64 f2ul(float a) { return a; } NI u8 f2c(float a) { return a; } NI s16 f2s(float a) { return a; }
NI float s2f(s16 a) { return a; } NI float c2f(u8 a) { return a; }
NI float dot(const float *a, const float *b, int n) { float s = 0; for (int i = 0; i < n; i++) s += a[i] * b[i]; return s; }
NI void mat(float r[4][4], float a[4][4], float c[4][4]) { for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { float s = 0; for (int k = 0; k < 4; k++) s += a[i][k] * c[k][j]; r[i][j] = s; } }
NI float poly(float x) { return ((((x * 0.1f + 0.2f) * x + 0.3f) * x + 0.4f) * x + 0.5f) * x + 0.6f; }
NI float same(float x) { return x * x + x / x - (x + x); }
NI float many(float a, float b, float c, float d, float e, float f, int i, float g) { return a - b * c + d / e - f * i + g; }
NI double dd(double a, double c, float f) { return a * c + f / a - (float)c; }
NI float d2f(double a) { return a; } NI double f2d(float a) { return a; }
NI int dcmp(double a, double b) { return (a < b) | (a <= b) << 1 | (a == b) << 2 | (a != b) << 3 | (a >= b) << 4; }
NI int mandel(float cr, float ci) { float x = 0, y = 0; int n = 0; while (n < 200 && x * x + y * y < 4) { float t = x * x - y * y + cr; y = 2 * x * y + ci; x = t; n++; } return n; }
void test(void) {
  u32 h[24] = {0}; double dh = 0;
#define H(i, v) h[i] = h[i] * 31 + (u32)(v)
  for (u32 i = 0; i < N; i++) {
    float x = V[i];
    H(0, b(neg(x))); H(1, b(fab(x))); if (!(x < 0)) H(2, b(sq(x))); H(3, b(same(x))); H(4, b(poly(x)));
    for (u32 j = 0; j < N; j++) {
      float y = V[j];
      H(5, b(add(x, y))); H(6, b(sub(x, y))); H(7, b(mul(x, y))); H(8, b(dv(x, y))); if (y == y && x == x) H(9, b(cps(x, y)));
      H(10, cmps(x, y)); H(11, br(x, y)); H(12, b(sel(x, y))); H(13, b(mx(x, y))); H(14, dcmp(x, y));
    }
  }
  for (int i = 0; i < 24; i++) rt_kv("h", h[i]);
  for (int i = 0; i < 12; i++) for (int j = 0; j < 12; j++) { float x = V[i % 9] , y = V[j % 9], z = V[(i + j) % 9] + 0.3f; H(15, b(fma_(x, y, z))); H(16, b(fms(x, y, z))); H(17, b(fnma(x, y, z))); H(18, b(many(x, y, z, 1.5f, x + 7, y, i, z))); }
  static const u32 I[] = { 0, 1, 2, 255, 65535, 16777215, 16777217, 0x7fffffff, 0x80000000, 0x80000001, 0xffffffff, 0xffffff80, 123456789 };
  for (u32 i = 0; i < 13; i++) { H(19, b(i2f(I[i]))); H(20, b(u2f(I[i]))); H(21, b(l2f((s64)(s32)I[i] * 77777))); H(22, b(ul2f((u64)I[i] << 31))); H(23, b(s2f(I[i]))); H(23, b(c2f(I[i]))); }
  for (int i = -40; i < 40; i++) { float x = i * 0.37f; H(19, f2i(x)); H(20, f2s(x)); H(21, f2l(x * 1e10f)); if (x >= 0) { H(20, f2u(x * 1.4e8f)); H(22, f2ul(x * 1e15f)); H(23, f2c(x)); } }
  for (int i = 0; i < 24; i++) rt_kv("i", h[i]);
  float a[4][4], c[4][4], r[4][4]; for (int i = 0; i < 16; i++) { (&a[0][0])[i] = i * 0.5f - 3; (&c[0][0])[i] = 2 - i * 0.25f; }
  mat(r, a, c); for (int i = 0; i < 16; i++) rt_kv("m", b((&r[0][0])[i]));
  rt_kv("dot", b(dot(V, V + 1, 9))); rt_kv("dot", b(dot(&a[0][0], &c[0][0], 16)));
  for (int i = 0; i < 6; i++) rt_kv64("dd", bd(dd(V[i + 2], V[i + 3], V[i + 4]))); rt_kv("d2f", b(d2f(1.23456789012345))); rt_kv64("f2d", bd(f2d(0.1f)));
  int m = 0; for (int y = -8; y < 8; y++) for (int x = -8; x < 8; x++) m = m * 3 + mandel(x * 0.25f, y * 0.2f); rt_kv("mandel", m); (void)dh;
}
