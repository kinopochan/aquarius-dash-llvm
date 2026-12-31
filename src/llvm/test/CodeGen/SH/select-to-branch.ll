; RUN: llc < %s -mtriple=sh-elf -verify-machineinstrs | FileCheck %s

; Both additions are behind one branch, and there is no zero to choose.
define i32 @two(i32 %x, i32 %y, i32 %v, i32 %a, i32 %b) {
; CHECK-LABEL: _two:
; CHECK-NOT:   mov #0
; CHECK:       cmp/g{{[te]}}
; CHECK-NOT:   mov #0
; CHECK:       b{{[tf]}}
; CHECK-NOT:   b{{[tf]}}
; CHECK:       rts
  %c = icmp slt i32 %a, %b
  %s = select i1 %c, i32 %v, i32 0
  %x1 = add i32 %x, %s
  %t = select i1 %c, i32 %a, i32 0
  %y1 = sub i32 %y, %t
  %r = xor i32 %x1, %y1
  ret i32 %r
}

; 0 - s is not "nothing" for the left side of a subtraction.
define i32 @lhs(i32 %x, i32 %v, i32 %a, i32 %b) {
; CHECK-LABEL: _lhs:
; CHECK:       mov #0
; CHECK:       sub
  %c = icmp slt i32 %a, %b
  %s = select i1 %c, i32 %v, i32 0
  %r = sub i32 %s, %x
  ret i32 %r
}
