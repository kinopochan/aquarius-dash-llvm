; RUN: llc -mtriple=sh-elf -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=sh-elf -O0 -verify-machineinstrs < %s -o /dev/null

; The delay slot, and the arguments on the stack.
define i32 @call(i32 %a) {
; CHECK-LABEL: _call:
; CHECK: sts.l pr, @-r15
; CHECK: jsr @r{{[0-9]+}}
; CHECK-NEXT: mov
; CHECK: lds.l @r15+, pr
; CHECK: rts
  %r = call i32 @callee(i32 1, i32 2, i32 3, i32 4, i32 %a)
  %s = add i32 %r, 1
  ret i32 %s
}
declare i32 @callee(i32, i32, i32, i32, i32)

; Constants: two instructions, 16 bits and 32 bits.
define i32 @consts(ptr %p) {
; CHECK-LABEL: _consts:
; CHECK-DAG: shll8
; CHECK-DAG: mov.w .LLIT[[A:[0-9]+]], r
; CHECK-DAG: mov.l .LLIT[[B:[0-9]+]], r
; CHECK: rts
; CHECK: .LLIT[[A]]:
; CHECK-NEXT: .short 12345
; CHECK: .LLIT[[B]]:
; CHECK-NEXT: .long 305419896
  store volatile i32 25600, ptr %p
  store volatile i32 12345, ptr %p
  store volatile i32 305419896, ptr %p
  ret i32 0
}

define i32 @loop(ptr %p, i32 %n) {
; CHECK-LABEL: _loop:
; CHECK: mov.l @r4+, [[V:r[0-9]+]]
; CHECK: dt r5
  %z = icmp eq i32 %n, 0
  br i1 %z, label %end, label %body
body:
  %i = phi i32 [ %n, %0 ], [ %i1, %body ]
  %q = phi ptr [ %p, %0 ], [ %q1, %body ]
  %s = phi i32 [ 0, %0 ], [ %s1, %body ]
  %v = load i32, ptr %q
  %s1 = add i32 %s, %v
  %q1 = getelementptr i32, ptr %q, i32 1
  %i1 = add i32 %i, -1
  %c = icmp eq i32 %i1, 0
  br i1 %c, label %end, label %body
end:
  %r = phi i32 [ 0, %0 ], [ %s1, %body ]
  ret i32 %r
}

; rte takes sr and pc from the stack, which nothing in its slot may move.
define void @handler() "interrupt" {
; CHECK-LABEL: _handler:
; CHECK: rte
; CHECK-NEXT: nop
  %v = load volatile i32, ptr @g
  %w = add i32 %v, 1
  store volatile i32 %w, ptr @g
  ret void
}
@g = global i32 0

define i64 @add64(i64 %a, i64 %b) {
; CHECK-LABEL: _add64:
; CHECK: clrt
; CHECK: addc r7, r{{[0-9]+}}
; CHECK: addc r6, r{{[0-9]+}}
  %r = add i64 %a, %b
  ret i64 %r
}

define void @trap() {
; CHECK-LABEL: _trap:
; CHECK: trapa #63
  call void @llvm.trap()
  unreachable
}
