; The instructions that Aquarius' has in addition to those of the SH-2.
; RUN: llc -mtriple=sh-elf -mcpu=aquarius-dash -verify-machineinstrs < %s | FileCheck %s --check-prefixes=CHECK,DASH
; RUN: llc -mtriple=sh-elf -mcpu=sh2 -verify-machineinstrs < %s | FileCheck %s --check-prefixes=CHECK,SH2

define i32 @rotl(i32 %x, i32 %n) {
; CHECK-LABEL: _rotl:
; DASH: mov r5, r0
; DASH: rotlv r0, r4
; SH2-NOT: rotlv
; CHECK: rts
  %r = call i32 @llvm.fshl.i32(i32 %x, i32 %x, i32 %n)
  ret i32 %r
}

define i32 @rotr(i32 %x, i32 %n) {
; CHECK-LABEL: _rotr:
; DASH: rotrv r0, r4
; SH2-NOT: rotrv
; CHECK: rts
  %r = call i32 @llvm.fshr.i32(i32 %x, i32 %x, i32 %n)
  ret i32 %r
}

define i32 @rotl1(i32 %x) {
; CHECK-LABEL: _rotl1:
; CHECK: rotl r{{[04]}}
  %r = call i32 @llvm.fshl.i32(i32 %x, i32 %x, i32 1)
  ret i32 %r
}

define i32 @divrem(i32 %a, i32 %b) {
; CHECK-LABEL: _divrem:
; DASH: divs r5, r4
; DASH-DAG: sts mach
; DASH-DAG: sts macl
; DASH-NOT: divs
; SH2: ___sdivsi3
  %q = sdiv i32 %a, %b
  %r = srem i32 %a, %b
  %x = xor i32 %q, %r
  ret i32 %x
}

define i32 @udiv(i32 %a, i32 %b) {
; CHECK-LABEL: _udiv:
; DASH: divu r5, r4
; DASH: sts mach, r0
; SH2: ___udivsi3
  %q = udiv i32 %a, %b
  ret i32 %q
}

define i32 @shl(i32 %a, i32 %n) {
; CHECK-LABEL: _shl:
; DASH: shld r5, r{{[04]}}
; SH2: ___ashlsi3
  %r = shl i32 %a, %n
  ret i32 %r
}

define i32 @cas(ptr %p, i32 %e, i32 %n) {
; CHECK-LABEL: _cas:
; DASH: mov r4, r0
; DASH: cas.l r5, r6, @r0
; SH2: ___sync_val_compare_and_swap_4
  %r = cmpxchg ptr %p, i32 %e, i32 %n seq_cst seq_cst
  %v = extractvalue { i32, i1 } %r, 0
  ret i32 %v
}
