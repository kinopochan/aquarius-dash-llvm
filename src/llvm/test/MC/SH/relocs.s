! GNU ld takes the addend of a data relocation from the section.
! RUN: llvm-mc -triple=sh-elf -filetype=obj %s -o %t
! RUN: llvm-readobj -h -r -x .data %t | FileCheck %s
! CHECK: Flags [ (0x2)
! CHECK: 0x0 R_SH_DIR32 ext 0x0
! CHECK: 0x4 R_SH_REL32 ext 0x0
! CHECK: 0x00000000 00000008 00000000
.data
.long ext+8
.long ext-.
