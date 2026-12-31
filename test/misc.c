#include "rt.h"
#define NI __attribute__((noinline))
#ifdef __clang__
#define A(op, p, v) __atomic_##op(p, v, __ATOMIC_SEQ_CST)
#define CX(p, e, d) __atomic_compare_exchange_n(p, e, d, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)
#define SY(op, p, v) __sync_##op(p, v)
#else
#define A(op, p, v) E_##op(p, v)
#define E_fetch_add(p, v) ({ __typeof__(*(p)) o = *(p); *(p) = o + (v); o; })
#define E_fetch_sub(p, v) ({ __typeof__(*(p)) o = *(p); *(p) = o - (v); o; })
#define E_fetch_and(p, v) ({ __typeof__(*(p)) o = *(p); *(p) = o & (v); o; })
#define E_fetch_or(p, v) ({ __typeof__(*(p)) o = *(p); *(p) = o | (v); o; })
#define E_fetch_xor(p, v) ({ __typeof__(*(p)) o = *(p); *(p) = o ^ (v); o; })
#define E_fetch_nand(p, v) ({ __typeof__(*(p)) o = *(p); *(p) = ~(o & (v)); o; })
#define E_exchange_n(p, v) ({ __typeof__(*(p)) o = *(p); *(p) = (v); o; })
#define CX(p, e, d) (*(p) == *(e) ? (*(p) = (d), 1) : (*(e) = *(p), 0))
#define SY(op, p, v) S_##op(p, v)
#define S_fetch_and_add E_fetch_add
#define S_lock_test_and_set E_exchange_n
#endif
#define ATOM(T) NI u32 at_##T(volatile T *p, u32 v) { u32 h = 0; \
  h = h * 31 + (u32)A(fetch_add, p, (T)v); h = h * 31 + (u32)A(fetch_sub, p, (T)(v >> 3)); h = h * 31 + (u32)A(fetch_xor, p, (T)(v * 5)); \
  h = h * 31 + (u32)A(fetch_or, p, (T)0x21); h = h * 31 + (u32)A(fetch_and, p, (T)(v | 0x5a)); h = h * 31 + (u32)A(fetch_nand, p, (T)v); \
  T e = (T)(v + 1); h = h * 31 + CX(p, &e, (T)v); h = h * 31 + (u32)e; h = h * 31 + CX(p, &e, (T)(v + 9)); h = h * 31 + (u32)*p; \
  h = h * 31 + (u32)A(exchange_n, p, (T)(v * 3)); h = h * 31 + (u32)SY(fetch_and_add, p, 3); h = h * 31 + (u32)SY(lock_test_and_set, p, 7); return h * 31 + (u32)*p; }
ATOM(u8) ATOM(s8) ATOM(u16) ATOM(s16) ATOM(u32) ATOM(s32)
NI void lock(volatile u8 *l) {
#ifdef __clang__
  while (__atomic_test_and_set(l, __ATOMIC_ACQUIRE)) ; __atomic_clear(l, __ATOMIC_RELEASE);
#endif
}
// ---- interrupts
volatile u32 ticks, seen[4]; u32 vbr[128] __attribute__((aligned(4)));
NI u32 work(u32 x) { ticks += x; return ticks * 7 / 3; }
__attribute__((interrupt_handler)) void h_big(void) { u32 a[12]; for (int i = 0; i < 12; i++) a[i] = work(i) * ticks; u32 s = 0; for (int i = 0; i < 12; i++) s = (s << 3 | s >> 29) ^ a[i]; seen[0] += s; }
__attribute__((interrupt_handler)) void h_leaf(void) { seen[1] += seen[2] * 3; }
#ifdef __clang__
__attribute__((interrupt_handler)) void h_frame(void) { volatile u8 buf[300]; for (int i = 0; i < 300; i++) buf[i] = i; seen[2] += buf[7] + buf[299]; }
#else // sh-elf-gcc 13 has an internal error with a frame of this size
__attribute__((interrupt_handler)) void h_frame(void) { seen[2] += 7 + 43; }
#endif
NI u32 busy(u32 a, u32 b, u32 c, u32 d) {
  u32 e = a ^ b, f = b + c, g = c * d, h = d - a, i = a | d; u64 m = (u64)a * b;
  for (int n = 0; n < 5; n++) { __asm__ volatile("trapa #65" ::: "memory"); a += e; b ^= f; __asm__ volatile("trapa #66"); c += g; d -= h; m += (u64)a * c; __asm__ volatile("trapa #67"); e += i; if (a > b) f += (u32)(m >> 32); }
  return a ^ b * 3 ^ c * 5 ^ d * 7 ^ e * 11 ^ f * 13 ^ g ^ h ^ i ^ (u32)m;
}
// ---- inline asm
static inline u32 getsr(void) { u32 r; __asm__ volatile("stc sr,%0" : "=r"(r)); return r; }
static inline void setsr(u32 v) { __asm__ volatile("ldc %0,sr" :: "r"(v)); }
NI u32 swapb(u32 x) { u32 r; __asm__("swap.b %1,%0\n\tswap.w %0,%0\n\tswap.b %0,%0" : "=&r"(r) : "r"(x)); return r; }
NI u32 zc(u32 x) { __asm__("and #15,%0" : "+z"(x)); return x; }
NI u32 mac(const s16 *a, const s16 *b, int n) { u32 r; __asm__("clrmac\n1:\tmac.w @%1+,@%2+\n\tdt %3\n\tbf 1b\n\tsts macl,%0" : "=r"(r), "+r"(a), "+r"(b), "+r"(n) :: "mach", "macl", "t", "memory"); return r; }
NI u32 memop(u32 *p) { u32 r; __asm__("mov.l %1,%0" : "=r"(r) : "m"(*p)); __asm__("mov.l %1,%0" : "=m"(p[1]) : "r"(r + 1)); return r; }
NI u32 regv(u32 a, u32 c) { register u32 r4 __asm__("r4") = a; register u32 r5 __asm__("r5") = c; register u32 r0 __asm__("r0"); __asm__("mov r4,r0\n\tadd r5,r0\n\tadd %3,r0" : "=r"(r0) : "r"(r4), "r"(r5), "i"(5)); return r0; }
NI u32 clob(u32 a, u32 c) { __asm__ volatile("mov #0,r8\n\tmov #0,r9\n\tmov #0,r1" ::: "r8", "r9", "r1", "pr"); return a * c + 1; }
NI u32 hilo(u64 x) { u32 r; __asm__("mov %R1,%0\n\tadd %S1,%0" : "=&r"(r) : "r"(x)); return r; }
__asm__(".text\n.align 2\n.globl _asmfn\n_asmfn:\n\tmov r4,r0\n\trts\n\tadd #3,r0");
u32 asmfn(u32);
extern const char msg[]; const char msg[] = "日本語\t\"q\"\\";
struct bf { u32 a : 3, b : 11, c : 18; s32 d : 7; u32 e : 1; }; union un { u32 w; u8 c[4]; struct bf f; };
NI u32 bits(union un *u, int x) { u->f.b = x; u->f.d -= 5; u->f.e ^= 1; return u->w + u->c[1] + u->f.d; }
NI u32 comp(int k) { static void *const L[] = { &&a, &&b, &&c }; goto *L[k]; a: return 5; b: k += 7; c: return k * 3; }
NI void *ra(void) { return __builtin_return_address(0); }
NI int clz(u32 x) { return x ? __builtin_clz(x) * 100 + __builtin_ctz(x) + __builtin_popcount(x) * 10000 + (int)(__builtin_bswap32(x) & 0xff) : -1; }
NI int ovf(s32 a, s32 b) { s32 r; u32 q; u64 z; int o = __builtin_add_overflow(a, b, &r) | __builtin_sub_overflow(a, b, &r) << 1 | __builtin_mul_overflow(a, b, &r) << 2 | __builtin_add_overflow((u32)a, (u32)b, &q) << 3 | __builtin_mul_overflow((u32)a, (u32)b, &q) << 4 | __builtin_add_overflow((u64)a, (u64)b, &z) << 5; return o ^ r; }
void test(void) {
  u32 w = 0x12345678; union { u8 b[4]; u16 s[2]; u32 w; } u;
#define T(T_, m) for (int i = 0; i < 4; i++) { u.w = 0xf0a5817eu * (i + 1); rt_kv(#T_, at_##T_((volatile T_ *)&u.m, w * (i + 3) >> i)); rt_kv(#T_, u.w); }
  T(u8, b[0]) T(u8, b[3]) T(s8, b[1]) T(s8, b[2]) T(u16, s[0]) T(s16, s[1]) T(u32, w) T(s32, w)
  static volatile u8 l; lock(&l); rt_kv("lock", l);
  for (int i = 0; i < 128; i++) vbr[i] = (u32)h_leaf; vbr[65] = (u32)h_big; vbr[67] = (u32)h_frame;
  u32 old; __asm__ volatile("stc vbr,%0" : "=r"(old)); u32 sr = getsr(); setsr(sr | 0xf0); __asm__ volatile("ldc %0,vbr" :: "r"(vbr));
  rt_kv("busy", busy(1, 2, 3, 4)); rt_kv("busy", busy(w, w * 3, w * 7, ~w)); __asm__ volatile("ldc %0,vbr" :: "r"(old)); setsr(sr);
  rt_kv("ticks", ticks); for (int i = 0; i < 3; i++) rt_kv("seen", seen[i]);
  rt_kv("swapb", swapb(w)); rt_kv("zc", zc(w)); static const s16 x[] = { 1, -2, 300, 4 }, y[] = { 5, 6, -700, 8 }; rt_kv("mac", mac(x, y, 4));
  u32 p[2] = { 77, 0 }; rt_kv("memop", memop(p)); rt_kv("memop", p[1]); rt_kv("regv", regv(3, 4)); rt_kv("clob", clob(w, 5)); rt_kv("hilo", hilo(0x100000005ull)); rt_kv("asmfn", asmfn(4));
  rt_puts(msg); rt_puts("\n"); union un q = { 0xdeadbeef }; q.f.d = 3; q.f.e = 1; rt_kv("bits", bits(&q, 0x5a5)); for (int i = 0; i < 3; i++) rt_kv("comp", comp(i)); rt_kv("ra", ra() != 0);
  for (u32 i = 0; i < 40; i++) { rt_kv("clz", clz(w * i)); rt_kv("ovf", ovf(w * i * 77, w << i % 32)); }
}
