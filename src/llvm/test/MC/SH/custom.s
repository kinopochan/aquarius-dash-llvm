! RUN: llvm-mc -triple=sh-elf -mcpu=aquarius-dash -show-encoding %s | FileCheck %s
! RUN: llvm-mc -triple=sh-elf -mcpu=aquarius-dash -filetype=obj %s | llvm-objdump -d - | FileCheck %s --check-prefix=DIS
! RUN: not llvm-mc -triple=sh-elf -mcpu=sh2 %s 2>&1 | FileCheck %s --check-prefix=ERR

! CHECK: divu r5, r4 ! encoding: [0x34,0x51]
! DIS: divu r5, r4
! ERR: error: instruction requires:
divu r5, r4
! CHECK: divs r5, r4 ! encoding: [0x34,0x59]
! DIS: divs r5, r4
divs r5, r4
! CHECK: shad r1, r2 ! encoding: [0x42,0x1c]
! DIS: shad r1, r2
shad r1, r2
! CHECK: shld r1, r2 ! encoding: [0x42,0x1d]
! DIS: shld r1, r2
shld r1, r2
! CHECK: rotlv r0, r7 ! encoding: [0x47,0x34]
! DIS: rotlv r0, r7
rotlv r0, r7
! CHECK: rotrv r0, r7 ! encoding: [0x47,0x35]
! DIS: rotrv r0, r7
rotrv r0, r7
! CHECK: cas.l r5, r6, @r0 ! encoding: [0x26,0x53]
! DIS: cas.l r5, r6, @r0
cas.l r5, r6, @r0
