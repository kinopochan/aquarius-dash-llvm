// The __sync functions that atomics call without cas.l. For the tests: nothing here
// keeps interrupts away.
#define F(N, n, T, X) T f_##N##_##n(volatile T *p, T v) __asm__("___sync_" #N "_" #n); \
  T f_##N##_##n(volatile T *p, T v) { T o = *p; *p = X; return o; }
#define G(n, T) F(fetch_and_add, n, T, o + v) F(fetch_and_sub, n, T, o - v) F(fetch_and_and, n, T, o & v) F(fetch_and_or, n, T, o | v) \
  F(fetch_and_xor, n, T, o ^ v) F(fetch_and_nand, n, T, ~(o & v)) F(lock_test_and_set, n, T, v) \
  T c_##n(volatile T *p, T e, T v) __asm__("___sync_val_compare_and_swap_" #n); \
  T c_##n(volatile T *p, T e, T v) { T o = *p; if (o == e) *p = v; return o; }
G(1, unsigned char) G(2, unsigned short) G(4, unsigned)
