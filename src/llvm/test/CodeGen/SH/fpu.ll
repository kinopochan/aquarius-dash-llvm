; The FPU of the hobicom is a device. Operands stay in its registers.
; RUN: llc -mtriple=sh-elf -mattr=+hobicom-fpu -verify-machineinstrs < %s | FileCheck %s --check-prefixes=CHECK,FPU
; RUN: llc -mtriple=sh-elf -verify-machineinstrs < %s | FileCheck %s --check-prefixes=CHECK,SOFT

define float @add(float %a, float %b) {
; CHECK-LABEL: _add:
; FPU-DAG: mov.l r4, @[[F:r[0-9]+]]
; FPU-DAG: mov.l r5, @(4,[[F]])
; FPU: mov.l r{{[0-9]+}}, @(12,[[F]])
; FPU: mov.l @(16,[[F]]), r0
; SOFT: ___addsf3
  %r = fadd float %a, %b
  ret float %r
}

define float @fma(float %a, float %b, float %c) {
; CHECK-LABEL: _fma:
; FPU: mov.l r6, @(8,
; FPU: mov.l @(16,
; SOFT: _fmaf
  %r = call float @llvm.fma.f32(float %a, float %b, float %c)
  ret float %r
}

; The second operation finds x where the first one left it.
define float @keep(float %x, float %y, float %z) {
; CHECK-LABEL: _keep:
; FPU-COUNT-1: mov.l r4, @
; FPU-NOT: mov.l r4, @
; CHECK: rts
  %a = fdiv float %x, %y
  %b = fsub float %x, %z
  %i = bitcast float %a to i32
  %j = bitcast float %b to i32
  %k = xor i32 %i, %j
  %r = bitcast i32 %k to float
  ret float %r
}
