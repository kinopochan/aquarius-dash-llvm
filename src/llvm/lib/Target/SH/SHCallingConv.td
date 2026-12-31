//===-- SHCallingConv.td - SuperH --*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// Compatible with sh-elf-gcc -m2.
def CC_SH : CallingConv<[
  CCIfByVal<CCPassByVal<4, 4>>,
  CCIfType<[i1, i8, i16], CCPromoteToType<i32>>,
  CCIfSRet<CCIfType<[i32], CCAssignToReg<[R2]>>>,
  CCIfType<[i32], CCAssignToReg<[R4, R5, R6, R7]>>,
  CCIfType<[i32], CCAssignToStack<4, 4>>
]>;

def RetCC_SH : CallingConv<[
  CCIfType<[i1, i8, i16], CCPromoteToType<i32>>,
  CCIfType<[i32], CCAssignToReg<[R0, R1]>>
]>;

// In the order in which they are pushed. pr is last, so that it is popped
// first and another pop is left for the delay slot of rts.
def CSR : CalleeSavedRegs<(add (sequence "R%u", 8, 14), PR)>;
def CSR_Interrupt : CalleeSavedRegs<(add (sequence "R%u", 0, 14), MACH, MACL,
                                         PR)>;
