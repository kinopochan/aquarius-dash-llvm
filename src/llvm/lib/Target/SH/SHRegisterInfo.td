//===-- SHRegisterInfo.td - SuperH --*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

class SHReg<string n, bits<4> Enc, int Dwarf> : Register<n> {
  let Namespace = "SH";
  let HWEncoding{3-0} = Enc;
  let DwarfNumbers = [Dwarf];
}

foreach i = 0-15 in
  def R#i : SHReg<"r"#i, i, i>;

def PR : SHReg<"pr", 0, 17>;
def GBR : SHReg<"gbr", 0, 18>;
def VBR : SHReg<"vbr", 0, 19>;
def MACH : SHReg<"mach", 0, 20>;
def MACL : SHReg<"macl", 0, 21>;
def SR : SHReg<"sr", 0, 22>;
// The T bit of SR.
def T : SHReg<"t", 0, 23>;

// r0 comes late: many instructions need it for something.
def GPR : RegisterClass<"SH", [i32], 32,
                        (add R1, R2, R3, R7, R6, R5, R4, R0,
                             (sequence "R%u", 8, 15))>;
// The only register that can be an index, and that has immediates for and, or,
// xor, tst and cmp/eq.
// Such values get their register before all others.
def GR0 : RegisterClass<"SH", [i32], 32, (add R0)> {
}
// The other operands of an instruction that has one in r0.
def GPRNR0 : RegisterClass<"SH", [i32], 32, (sub GPR, R0)>;
// For the target of a tail call.
def GPRTC : RegisterClass<"SH", [i32], 32, (add R1, R2, R3, R7, R6, R5, R4, R0)>;

let isAllocatable = 0 in {
  def TR : RegisterClass<"SH", [i32], 32, (add T)> { let CopyCost = -1; }
  def MAC : RegisterClass<"SH", [i32], 32, (add MACH, MACL)>;
  def PRR : RegisterClass<"SH", [i32], 32, (add PR)>;
  def CR : RegisterClass<"SH", [i32], 32, (add SR, GBR, VBR)>;
}
