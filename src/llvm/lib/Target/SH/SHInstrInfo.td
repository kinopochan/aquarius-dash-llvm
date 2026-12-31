//===-- SHInstrInfo.td - SuperH --*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

//===----------------------------------------------------------------------===//
// Formats
//===----------------------------------------------------------------------===//

class SHInst<dag outs, dag ins, string asm, list<dag> pattern = []>
    : Instruction {
  let Namespace = "SH";
  let Size = 2;
  let OutOperandList = outs;
  let InOperandList = ins;
  let AsmString = asm;
  let Pattern = pattern;
  let DecoderNamespace = "SH";
  let hasSideEffects = 0;
  let mayLoad = 0;
  let mayStore = 0;
  field bits<16> Inst;
  field bits<16> SoftFail = 0;
}

class Pseudo<dag outs, dag ins, list<dag> pattern = []>
    : SHInst<outs, ins, "", pattern> {
  let isPseudo = 1;
  let isCodeGenOnly = 1;
}

// 0000000000000000
class F0<bits<16> enc, string asm, list<dag> pattern = []>
    : SHInst<(outs), (ins), asm, pattern> {
  let Inst = enc;
}
// oooo nnnn ffff ffff
class FN<bits<4> op, bits<8> fn, dag outs, dag ins, string asm,
         list<dag> pattern = []> : SHInst<outs, ins, asm, pattern> {
  bits<4> rn;
  let Inst = {op, rn, fn};
}
// oooo mmmm ffff ffff
class FM<bits<4> op, bits<8> fn, dag outs, dag ins, string asm,
         list<dag> pattern = []> : SHInst<outs, ins, asm, pattern> {
  bits<4> rm;
  let Inst = {op, rm, fn};
}
// oooo nnnn mmmm ffff
class FNM<bits<4> op, bits<4> fn, dag outs, dag ins, string asm,
          list<dag> pattern = []> : SHInst<outs, ins, asm, pattern> {
  bits<4> rn;
  bits<4> rm;
  let Inst = {op, rn, rm, fn};
}
// oooo nnnn iiii iiii
class FNI<bits<4> op, dag outs, dag ins, string asm, list<dag> pattern = []>
    : SHInst<outs, ins, asm, pattern> {
  bits<4> rn;
  bits<8> imm;
  let Inst = {op, rn, imm};
}
// oooo oooo iiii iiii
class FI<bits<8> op, dag outs, dag ins, string asm, list<dag> pattern = []>
    : SHInst<outs, ins, asm, pattern> {
  bits<8> imm;
  let Inst = {op, imm};
}

//===----------------------------------------------------------------------===//
// Operands
//===----------------------------------------------------------------------===//

class ImmClass<string n> : AsmOperandClass {
  let Name = n;
  let RenderMethod = "addImmOperands";
}
def SImm8Class : ImmClass<"SImm8">;
def UImm8Class : ImmClass<"UImm8">;

def simm8 : Operand<i32>, ImmLeaf<i32, [{ return isInt<8>(Imm); }]> {
  let PrintMethod = "printImm";
  let ParserMatchClass = SImm8Class;
  let DecoderMethod = "decodeSImm8";
}
def uimm8 : Operand<i32>, ImmLeaf<i32, [{ return isUInt<8>(Imm); }]> {
  let PrintMethod = "printImm";
  let ParserMatchClass = UImm8Class;
}

class MemClass<string n> : AsmOperandClass {
  let Name = n;
  let RenderMethod = "add"#n#"Operands";
}
class MemOp<string n, dag ops> : Operand<i32> {
  let MIOperandInfo = ops;
  let PrintMethod = "print"#n;
  let ParserMatchClass = MemClass<n>;
}
// Never r0 when it comes from the compiler; the assembler takes it.
def AnyGPR : AsmOperandClass {
  let Name = "AnyGPR";
  let RenderMethod = "addRegOperands";
}
def rnr0 : RegisterOperand<GPRNR0> {
  let ParserMatchClass = AnyGPR;
  let DecoderMethod = "DecodeGPRRegisterClass";
}

// @Rn, @Rn+, @-Rn
let DecoderMethod = "DecodeGPRRegisterClass" in {
  def mem_r : MemOp<"MemR", (ops GPR)>;
  def mem_inc : MemOp<"MemInc", (ops GPR)>;
  def mem_dec : MemOp<"MemDec", (ops GPR)>;
}
// @(r0,Rn)
def mem_rr : MemOp<"MemRR", (ops rnr0, GR0)>;
// @r0, of cas.l
def mem_r0 : MemOp<"MemR", (ops GR0)> { let DecoderMethod = "decodeNothing"; }
// @(disp,Rn); the displacement is in bytes here and scaled in the encoding.
class Disp<int scale> : Operand<i32> {
  let EncoderMethod = "getScaledImm<"#scale#">";
  let DecoderMethod = "decodeScaledImm<"#scale#">";
}
def disp1 : Disp<1>;
def disp2 : Disp<2>;
def disp4 : Disp<4>;
def mem_ri1 : MemOp<"MemRI1", (ops GPR, disp1)> { let PrintMethod = "printMemRI"; }
def mem_ri2 : MemOp<"MemRI2", (ops GPR, disp2)> { let PrintMethod = "printMemRI"; }
def mem_ri4 : MemOp<"MemRI4", (ops GPR, disp4)> { let PrintMethod = "printMemRI"; }
// @(disp,gbr)
class MemGBR<int scale> : Disp<scale> {
  let PrintMethod = "printMemGBR";
  let ParserMatchClass = MemClass<"MemGBR"#scale>;
}
def mem_gbr1 : MemGBR<1>;
def mem_gbr2 : MemGBR<2>;
def mem_gbr4 : MemGBR<4>;

class PCRelOp<string n, string enc> : Operand<OtherVT> {
  let PrintMethod = "printPCRel";
  let ParserMatchClass = ImmClass<n>;
  let EncoderMethod = enc;
  let OperandType = "OPERAND_PCREL";
}
def brtarget8 : PCRelOp<"BrTarget8", "getBr8Value"> {
  let DecoderMethod = "decodeBranch<8>";
  let PrintMethod = "printBranchOperand";
}
def brtarget12 : PCRelOp<"BrTarget12", "getBr12Value"> {
  let DecoderMethod = "decodeBranch<12>";
  let PrintMethod = "printBranchOperand";
}
// The operand of mov.w/mov.l @(disp,PC) and of mova: a label.
def pcrel2 : PCRelOp<"PCRel2", "getLit2Value"> {
  let DecoderMethod = "decodeScaledImm<2>";
  let OperandType = "OPERAND_UNKNOWN";
}
def pcrel4 : PCRelOp<"PCRel4", "getLit4Value"> {
  let DecoderMethod = "decodeScaledImm<4>";
  let OperandType = "OPERAND_UNKNOWN";
}

def addr_r : ComplexPattern<i32, 1, "selectAddrR">;
def addr_rr : ComplexPattern<i32, 2, "selectAddrRR", [], [], 20>;
def addr_ri1 : ComplexPattern<i32, 2, "selectAddrRI<1>", [], [], 10>;
def addr_ri2 : ComplexPattern<i32, 2, "selectAddrRI<2>", [], [], 10>;
def addr_ri4 : ComplexPattern<i32, 2, "selectAddrRI<4>", [], [], 10>;

//===----------------------------------------------------------------------===//
// Nodes
//===----------------------------------------------------------------------===//

// The T bit is a value of type i32 that only lives in the register T, in the way
// of EFLAGS on X86.
def SDT_SHCmp : SDTypeProfile<1, 2, [SDTCisVT<0, i32>, SDTCisVT<1, i32>,
                                     SDTCisVT<2, i32>]>;
def SDT_SHCmp0 : SDTypeProfile<1, 1, [SDTCisVT<0, i32>, SDTCisVT<1, i32>]>;
def SDT_SHCarry : SDTypeProfile<2, 3, [SDTCisVT<0, i32>, SDTCisVT<1, i32>,
                                       SDTCisVT<2, i32>, SDTCisVT<3, i32>,
                                       SDTCisVT<4, i32>]>;
def SDT_SHSelect : SDTypeProfile<1, 4, [SDTCisVT<0, i32>, SDTCisVT<1, i32>,
                                        SDTCisVT<2, i32>, SDTCisVT<3, i32>,
                                        SDTCisVT<4, i32>]>;
def SDT_SHBr : SDTypeProfile<0, 2, [SDTCisVT<0, OtherVT>, SDTCisVT<1, i32>]>;
def SDT_SHCall : SDTypeProfile<0, -1, [SDTCisVT<0, i32>]>;
def SDT_SHCas : SDTypeProfile<2, 3, [SDTCisVT<0, i32>, SDTCisVT<1, i32>,
                                     SDTCisVT<2, i32>, SDTCisVT<3, i32>,
                                     SDTCisVT<4, i32>]>;

def SHcmpeq : SDNode<"SHISD::CMPEQ", SDT_SHCmp, [SDNPCommutative]>;
def SHcmphs : SDNode<"SHISD::CMPHS", SDT_SHCmp>;
def SHcmpge : SDNode<"SHISD::CMPGE", SDT_SHCmp>;
def SHcmphi : SDNode<"SHISD::CMPHI", SDT_SHCmp>;
def SHcmpgt : SDNode<"SHISD::CMPGT", SDT_SHCmp>;
def SHtst : SDNode<"SHISD::TST", SDT_SHCmp, [SDNPCommutative]>;
def SHcmppl : SDNode<"SHISD::CMPPL", SDT_SHCmp0>;
def SHcmppz : SDNode<"SHISD::CMPPZ", SDT_SHCmp0>;
def SHclrt : SDNode<"SHISD::CLRT", SDTypeProfile<1, 0, [SDTCisVT<0, i32>]>>;

def SHmovt : SDNode<"SHISD::MOVT", SDT_SHCmp0>;   // T
def SHnott : SDNode<"SHISD::NOTT", SDT_SHCmp0>;   // 1 - T
def SHmaskt : SDNode<"SHISD::MASKT", SDT_SHCmp0>; // 0 - T
def SHaddc : SDNode<"SHISD::ADDC", SDT_SHCarry>;
def SHsubc : SDNode<"SHISD::SUBC", SDT_SHCarry>;
// (value if T, value if not T, unused, T)
def SHselect : SDNode<"SHISD::SELECT", SDT_SHSelect>;
def SHbt : SDNode<"SHISD::BT", SDT_SHBr, [SDNPHasChain]>;
def SHbf : SDNode<"SHISD::BF", SDT_SHBr, [SDNPHasChain]>;

// The address of a symbol, or a constant that takes a memory access.
def SHaddr : SDNode<"SHISD::ADDR", SDTypeProfile<1, 1, [SDTCisVT<0, i32>,
                                                       SDTCisVT<1, i32>]>>;

def SHcall : SDNode<"SHISD::CALL", SDT_SHCall,
                    [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue, SDNPVariadic]>;
def SHtailcall : SDNode<"SHISD::TAILCALL", SDT_SHCall,
                        [SDNPHasChain, SDNPOptInGlue, SDNPVariadic]>;
def SHret : SDNode<"SHISD::RET", SDTNone,
                   [SDNPHasChain, SDNPOptInGlue, SDNPVariadic]>;
def SHrte : SDNode<"SHISD::RTE", SDTNone, [SDNPHasChain]>;
// old, T = (address, expected, new)
def SHcas : SDNode<"SHISD::CAS", SDT_SHCas,
                   [SDNPHasChain, SDNPMayStore, SDNPMayLoad, SDNPMemOperand]>;

def callseq_start : SDNode<"ISD::CALLSEQ_START",
                           SDCallSeqStart<[SDTCisVT<0, i32>, SDTCisVT<1, i32>]>,
                           [SDNPHasChain, SDNPOutGlue]>;
def callseq_end : SDNode<"ISD::CALLSEQ_END",
                         SDCallSeqEnd<[SDTCisVT<0, i32>, SDTCisVT<1, i32>]>,
                         [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue]>;

//===----------------------------------------------------------------------===//
// Moves of constants and registers
//===----------------------------------------------------------------------===//

def MOV : FNM<0x6, 0x3, (outs GPR:$rn), (ins GPR:$rm), "mov\t$rm, $rn">;
let isReMaterializable = 1, isAsCheapAsAMove = 1, isMoveImm = 1 in
def MOVI : FNI<0xe, (outs GPR:$rn), (ins simm8:$imm), "mov\t$imm, $rn",
               [(set i32:$rn, simm8:$imm)]>;

// Any constant or address. After register allocation this becomes a short
// sequence of instructions or a load from a constant pool.
let isReMaterializable = 1, isMoveImm = 1, Size = 4 in
def MOVi32 : Pseudo<(outs GPR:$rn), (ins i32imm:$imm),
                    [(set i32:$rn, (SHaddr timm:$imm))]>;
def as_timm : SDNodeXForm<imm, [{
  return CurDAG->getSignedTargetConstant(N->getSExtValue(), SDLoc(N), MVT::i32);
}]>;
def : Pat<(i32 imm:$imm), (MOVi32 (as_timm $imm))>;
def : Pat<(SHaddr tglobaladdr:$a), (MOVi32 tglobaladdr:$a)>;
def : Pat<(SHaddr texternalsym:$a), (MOVi32 texternalsym:$a)>;
def : Pat<(SHaddr tblockaddress:$a), (MOVi32 tblockaddress:$a)>;
def : Pat<(SHaddr tconstpool:$a), (MOVi32 tconstpool:$a)>;
def : Pat<(SHaddr tjumptable:$a), (MOVi32 tjumptable:$a)>;

// The address of a stack slot plus a constant.
let isReMaterializable = 1, Size = 6 in
def LEA_FI : Pseudo<(outs GPR:$rn), (ins GPR:$base, i32imm:$off)>;

let mayLoad = 1 in {
  def MOVW_PC : SHInst<(outs GPR:$rn), (ins pcrel2:$disp), "mov.w\t$disp, $rn"> {
    bits<4> rn;
    bits<8> disp;
    let Inst = {0b1001, rn, disp};
  }
  def MOVL_PC : SHInst<(outs GPR:$rn), (ins pcrel4:$disp), "mov.l\t$disp, $rn"> {
    bits<4> rn;
    bits<8> disp;
    let Inst = {0b1101, rn, disp};
  }
}
def MOVA : SHInst<(outs GR0:$rd), (ins pcrel4:$disp), "mova\t$disp, $rd"> {
  bits<8> disp;
  let Inst = {0b11000111, disp};
}
// A word of a constant pool: label, value.
let hasSideEffects = 1, Size = 4, isNotDuplicable = 1 in
def POOL_ENTRY : Pseudo<(outs), (ins i32imm:$label, i32imm:$value, i32imm:$bytes)>;

def MOVT : FN<0x0, 0x29, (outs GPR:$rn), (ins), "movt\t$rn",
              [(set i32:$rn, (SHmovt T))]> { let Uses = [T]; }

//===----------------------------------------------------------------------===//
// Loads and stores
//===----------------------------------------------------------------------===//

multiclass Mem<string sfx, bits<2> sz> {
  let mayLoad = 1 in {
    def _Lr : FNM<0x6, {0b00, sz}, (outs GPR:$rn), (ins mem_r:$rm),
                  "mov."#sfx#"\t$rm, $rn">;
    def _Lrr : SHInst<(outs GPR:$rn), (ins (mem_rr $rm, $idx):$addr),
                      "mov."#sfx#"\t$addr, $rn"> {
      bits<4> rn;
      bits<4> rm;
      let Inst = {0b0000, rn, rm, 0b11, sz};
    }
    let Constraints = "$wb = $rm" in
    def _Linc : FNM<0x6, {0b01, sz}, (outs GPR:$rn, GPR:$wb), (ins mem_inc:$rm),
                    "mov."#sfx#"\t$rm, $rn">;
  }
  let mayStore = 1 in {
    def _Sr : FNM<0x2, {0b00, sz}, (outs), (ins GPR:$rm, mem_r:$rn),
                  "mov."#sfx#"\t$rm, $rn">;
    def _Srr : SHInst<(outs), (ins rnr0:$rm, (mem_rr $rn, $idx):$addr),
                      "mov."#sfx#"\t$rm, $addr"> {
      bits<4> rn;
      bits<4> rm;
      let Inst = {0b0000, rn, rm, 0b01, sz};
    }
    let Constraints = "$wb = $rn" in
    def _Sdec : FNM<0x2, {0b01, sz}, (outs GPR:$wb), (ins GPR:$rm, mem_dec:$rn),
                    "mov."#sfx#"\t$rm, $rn">;
  }
}
defm MOVB : Mem<"b", 0b00>;
defm MOVW : Mem<"w", 0b01>;
defm MOVL : Mem<"l", 0b10>;

// The short forms with a displacement go through r0, except for mov.l.
class LoadR0<bits<8> op, string sfx, Operand ri>
    : SHInst<(outs GR0:$rd), (ins (ri $rm, $disp):$addr),
             "mov."#sfx#"\t$addr, $rd"> {
  bits<4> rm;
  bits<4> disp;
  let Inst = {op, rm, disp};
  let mayLoad = 1;
}
class StoreR0<bits<8> op, string sfx, Operand ri>
    : SHInst<(outs), (ins GR0:$rs, (ri $rn, $disp):$addr),
             "mov."#sfx#"\t$rs, $addr"> {
  bits<4> rn;
  bits<4> disp;
  let Inst = {op, rn, disp};
  let mayStore = 1;
}
def MOVB_Lri : LoadR0<0x84, "b", mem_ri1>;
def MOVW_Lri : LoadR0<0x85, "w", mem_ri2>;
def MOVB_Sri : StoreR0<0x80, "b", mem_ri1>;
def MOVW_Sri : StoreR0<0x81, "w", mem_ri2>;
let mayLoad = 1 in
def MOVL_Lri : SHInst<(outs GPR:$rn), (ins (mem_ri4 $rm, $disp):$addr),
                      "mov.l\t$addr, $rn"> {
  bits<4> rn;
  bits<4> rm;
  bits<4> disp;
  let Inst = {0b0101, rn, rm, disp};
}
let mayStore = 1 in
def MOVL_Sri : SHInst<(outs), (ins GPR:$rm, (mem_ri4 $rn, $disp):$addr),
                      "mov.l\t$rm, $addr"> {
  bits<4> rn;
  bits<4> rm;
  bits<4> disp;
  let Inst = {0b0001, rn, rm, disp};
}

multiclass LoadPats<string I, PatFrags frag, ComplexPattern ri> {
  def : Pat<(i32 (frag addr_rr:$a)), (!cast<Instruction>(I#"_Lrr") addr_rr:$a)>;
  def : Pat<(i32 (frag ri:$a)), (!cast<Instruction>(I#"_Lri") ri:$a)>;
  def : Pat<(i32 (frag addr_r:$a)), (!cast<Instruction>(I#"_Lr") addr_r:$a)>;
}
multiclass StorePats<string I, PatFrags frag, ComplexPattern ri> {
  def : Pat<(frag i32:$v, addr_rr:$a),
            (!cast<Instruction>(I#"_Srr") $v, addr_rr:$a)>;
  def : Pat<(frag i32:$v, ri:$a),
            (!cast<Instruction>(I#"_Sri") $v, ri:$a)>;
  def : Pat<(frag i32:$v, addr_r:$a),
            (!cast<Instruction>(I#"_Sr") GPR:$v, addr_r:$a)>;
}
defm : LoadPats<"MOVB", sextloadi8, addr_ri1>;
defm : LoadPats<"MOVB", extloadi8, addr_ri1>;
defm : LoadPats<"MOVB", atomic_load_asext_8, addr_ri1>;
defm : LoadPats<"MOVB", atomic_load_aext_8, addr_ri1>;
defm : LoadPats<"MOVW", sextloadi16, addr_ri2>;
defm : LoadPats<"MOVW", extloadi16, addr_ri2>;
defm : LoadPats<"MOVW", atomic_load_asext_16, addr_ri2>;
defm : LoadPats<"MOVW", atomic_load_aext_16, addr_ri2>;
defm : LoadPats<"MOVL", load, addr_ri4>;
defm : LoadPats<"MOVL", atomic_load_nonext_32, addr_ri4>;
defm : StorePats<"MOVB", truncstorei8, addr_ri1>;
defm : StorePats<"MOVB", atomic_store_8, addr_ri1>;
defm : StorePats<"MOVW", truncstorei16, addr_ri2>;
defm : StorePats<"MOVW", atomic_store_16, addr_ri2>;
defm : StorePats<"MOVL", store, addr_ri4>;
defm : StorePats<"MOVL", atomic_store_32, addr_ri4>;

// @(disp,GBR) and the byte operations on memory: for the assembler only.
multiclass GBRMem<string sfx, bits<2> sz, Operand op> {
  let mayLoad = 1, Uses = [GBR] in
  def _Lgbr : SHInst<(outs GR0:$rd), (ins op:$disp), "mov."#sfx#"\t$disp, $rd"> {
    bits<8> disp;
    let Inst = {0b110001, sz, disp};
  }
  let mayStore = 1, Uses = [GBR] in
  def _Sgbr : SHInst<(outs), (ins GR0:$rs, op:$disp),
                     "mov."#sfx#"\t$rs, $disp"> {
    bits<8> disp;
    let Inst = {0b110000, sz, disp};
  }
}
defm MOVB : GBRMem<"b", 0b00, mem_gbr1>;
defm MOVW : GBRMem<"w", 0b01, mem_gbr2>;
defm MOVL : GBRMem<"l", 0b10, mem_gbr4>;
let mayLoad = 1, Uses = [R0, GBR] in {
  let Defs = [T] in
  def TSTB : FI<0xcc, (outs), (ins uimm8:$imm), "tst.b\t$imm, @(r0,gbr)">;
  let mayStore = 1 in {
    def ANDB : FI<0xcd, (outs), (ins uimm8:$imm), "and.b\t$imm, @(r0,gbr)">;
    def XORB : FI<0xce, (outs), (ins uimm8:$imm), "xor.b\t$imm, @(r0,gbr)">;
    def ORB : FI<0xcf, (outs), (ins uimm8:$imm), "or.b\t$imm, @(r0,gbr)">;
  }
}

//===----------------------------------------------------------------------===//
// Arithmetic
//===----------------------------------------------------------------------===//

// rn = rn op rm
class ALU2<bits<4> op, bits<4> fn, string m, SDPatternOperator node = null_frag>
    : FNM<op, fn, (outs GPR:$rn), (ins GPR:$src, GPR:$rm), m#"\t$rm, $rn",
          [(set i32:$rn, (node i32:$src, i32:$rm))]> {
  let Constraints = "$src = $rn";
}
// rn = op rm
class ALU1<bits<4> op, bits<4> fn, string m, SDPatternOperator node = null_frag>
    : FNM<op, fn, (outs GPR:$rn), (ins GPR:$rm), m#"\t$rm, $rn",
          [(set i32:$rn, (node i32:$rm))]>;

let isCommutable = 1 in {
  def ADD : ALU2<0x3, 0xc, "add", add>;
  def AND : ALU2<0x2, 0x9, "and", and>;
  def OR : ALU2<0x2, 0xb, "or", or>;
  def XOR : ALU2<0x2, 0xa, "xor", xor>;
}
def SUB : ALU2<0x3, 0x8, "sub", sub>;
let Constraints = "$src = $rn", isAsCheapAsAMove = 0 in
def ADDI : FNI<0x7, (outs GPR:$rn), (ins GPR:$src, simm8:$imm),
               "add\t$imm, $rn", [(set i32:$rn, (add i32:$src, simm8:$imm))]>;

// Two add #imm are as short as a constant from memory and take no register.
def imm_add2 : ImmLeaf<i32, [{ return Imm >= -256 && Imm <= 254; }]>;
def add2_lo : SDNodeXForm<imm, [{
  int64_t V = N->getSExtValue();
  return CurDAG->getSignedTargetConstant(V < 0 ? -128 : 127, SDLoc(N), MVT::i32);
}]>;
def add2_hi : SDNodeXForm<imm, [{
  int64_t V = N->getSExtValue();
  return CurDAG->getSignedTargetConstant(V < 0 ? V + 128 : V - 127, SDLoc(N), MVT::i32);
}]>;
def : Pat<(add i32:$a, imm_add2:$i),
          (ADDI (ADDI $a, (add2_lo $i)), (add2_hi $i))>;

class LogicImm<bits<8> op, string m, SDNode node>
    : FI<op, (outs GR0:$rd), (ins GR0:$src, uimm8:$imm), m#"\t$imm, $rd",
         [(set i32:$rd, (node i32:$src, uimm8:$imm))]> {
  let Constraints = "$src = $rd";
}
def ANDI : LogicImm<0xc9, "and", and>;
def XORI : LogicImm<0xca, "xor", xor>;
def ORI : LogicImm<0xcb, "or", or>;

def NEG : ALU1<0x6, 0xb, "neg", ineg>;
def NOT : ALU1<0x6, 0x7, "not", not>;
def EXTUB : ALU1<0x6, 0xc, "extu.b">;
def EXTUW : ALU1<0x6, 0xd, "extu.w">;
def EXTSB : ALU1<0x6, 0xe, "exts.b">;
def EXTSW : ALU1<0x6, 0xf, "exts.w">;
let AddedComplexity = 5 in {
  def : Pat<(and i32:$a, 0xff), (EXTUB $a)>;
  def : Pat<(and i32:$a, 0xffff), (EXTUW $a)>;
}
def : Pat<(sext_inreg i32:$a, i8), (EXTSB $a)>;
def : Pat<(sext_inreg i32:$a, i16), (EXTSW $a)>;
def : Pat<(i32 (atomic_load_azext_8 addr_r:$a)), (EXTUB (MOVB_Lr addr_r:$a))>;
def : Pat<(i32 (atomic_load_azext_16 addr_r:$a)), (EXTUW (MOVW_Lr addr_r:$a))>;

def SWAPB : ALU1<0x6, 0x8, "swap.b">;
def SWAPW : ALU1<0x6, 0x9, "swap.w">;
def : Pat<(rotl i32:$a, (i32 16)), (SWAPW $a)>;
def : Pat<(rotr i32:$a, (i32 16)), (SWAPW $a)>;
def : Pat<(bswap i32:$a), (SWAPB (SWAPW (SWAPB $a)))>;
def : Pat<(srl (bswap i32:$a), (i32 16)), (EXTUW (SWAPB $a))>;
// The low half of rm above the high half of rn.
def XTRCT : ALU2<0x2, 0xd, "xtrct">;
def : Pat<(or (srl i32:$n, (i32 16)), (shl i32:$m, (i32 16))), (XTRCT $n, $m)>;
def : Pat<(or (shl i32:$m, (i32 16)), (srl i32:$n, (i32 16))), (XTRCT $n, $m)>;
def : Pat<(or (and i32:$n, 0xffff), (shl i32:$m, (i32 16))),
          (XTRCT (SWAPW $n), $m)>;

let Defs = [T], Uses = [T] in {
  let isCommutable = 1 in
  def ADDC : FNM<0x3, 0xe, (outs GPR:$rn), (ins GPR:$src, GPR:$rm),
                 "addc\t$rm, $rn",
                 [(set i32:$rn, T, (SHaddc i32:$src, i32:$rm, T))]> {
    let Constraints = "$src = $rn";
  }
  def SUBC : FNM<0x3, 0xa, (outs GPR:$rn), (ins GPR:$src, GPR:$rm),
                 "subc\t$rm, $rn",
                 [(set i32:$rn, T, (SHsubc i32:$src, i32:$rm, T))]> {
    let Constraints = "$src = $rn";
  }
  def NEGC : ALU1<0x6, 0xa, "negc">;
  // subc rn, rn
  def SUBC_SAME : Pseudo<(outs GPR:$rn), (ins), [(set i32:$rn, (SHmaskt T))]>;
}
def : Pat<(SHnott T), (NEGC (MOVI -1))>;
let Defs = [T] in {
  def ADDV : ALU2<0x3, 0xf, "addv">;
  def SUBV : ALU2<0x3, 0xb, "subv">;
  // rn = rn - 1, T = rn == 0; selected by hand.
  def DT : FN<0x4, 0x10, (outs GPR:$rn), (ins GPR:$src), "dt\t$rn"> {
    let Constraints = "$src = $rn";
  }
}

//===----------------------------------------------------------------------===//
// Multiplication and division. The results are in MACH and MACL.
//===----------------------------------------------------------------------===//

class MacOp<bits<4> op, bits<4> fn, string m>
    : FNM<op, fn, (outs), (ins GPR:$rn, GPR:$rm), m#"\t$rm, $rn">;
let isCommutable = 1 in {
  let Defs = [MACL] in {
    def MULL : MacOp<0x0, 0x7, "mul.l">;
    def MULSW : MacOp<0x2, 0xf, "muls.w">;
    def MULUW : MacOp<0x2, 0xe, "mulu.w">;
  }
  let Defs = [MACH, MACL] in {
    def DMULS : MacOp<0x3, 0xd, "dmuls.l">;
    def DMULU : MacOp<0x3, 0x5, "dmulu.l">;
  }
}
// MACH = rn / rm, MACL = rn % rm
let Defs = [MACH, MACL], Predicates = [HasDiv] in {
  def DIVU : MacOp<0x3, 0x1, "divu">;
  def DIVS : MacOp<0x3, 0x9, "divs">;
}
let mayLoad = 1, Defs = [MACH, MACL], Uses = [MACH, MACL],
    Constraints = "$wbn = $rn, $wbm = $rm" in {
  def MACL_inc : FNM<0x0, 0xf, (outs GPR:$wbn, GPR:$wbm),
                     (ins mem_inc:$rn, mem_inc:$rm), "mac.l\t$rm, $rn">;
  def MACW_inc : FNM<0x4, 0xf, (outs GPR:$wbn, GPR:$wbm),
                     (ins mem_inc:$rn, mem_inc:$rm), "mac.w\t$rm, $rn">;
}
let Defs = [MACH, MACL] in
def CLRMAC : F0<0x0028, "clrmac">;

//===----------------------------------------------------------------------===//
// Shifts and rotates
//===----------------------------------------------------------------------===//

// rn = op rn
class Sh<bits<8> fn, string m, list<dag> pattern = []>
    : FN<0x4, fn, (outs GPR:$rn), (ins GPR:$src), m#"\t$rn", pattern> {
  let Constraints = "$src = $rn";
}
def SHLL2 : Sh<0x08, "shll2">;
def SHLL8 : Sh<0x18, "shll8">;
def SHLL16 : Sh<0x28, "shll16">;
def SHLR2 : Sh<0x09, "shlr2">;
def SHLR8 : Sh<0x19, "shlr8">;
def SHLR16 : Sh<0x29, "shlr16">;
let Defs = [T] in {
  def SHLL : Sh<0x00, "shll">;
  def SHLR : Sh<0x01, "shlr">;
  def SHAL : Sh<0x20, "shal">;
  def SHAR : Sh<0x21, "shar">;
  def ROTL : Sh<0x04, "rotl", [(set i32:$rn, (rotl i32:$src, (i32 1)))]>;
  def ROTR : Sh<0x05, "rotr", [(set i32:$rn, (rotr i32:$src, (i32 1)))]>;
  let Uses = [T] in {
    def ROTCL : Sh<0x24, "rotcl">;
    def ROTCR : Sh<0x25, "rotcr">;
  }
}
def : Pat<(rotl i32:$a, (i32 31)), (ROTR $a)>;
def : Pat<(rotr i32:$a, (i32 31)), (ROTL $a)>;

let Predicates = [HasShad] in {
  // Left by rm if it is positive, else right by -rm (modulo 32).
  def SHAD : ALU2<0x4, 0xc, "shad">;
  def SHLD : ALU2<0x4, 0xd, "shld", shl>;
  def : Pat<(srl i32:$a, i32:$n), (SHLD $a, (NEG $n))>;
  def : Pat<(sra i32:$a, i32:$n), (SHAD $a, (NEG $n))>;
}
let Predicates = [HasRotv], Constraints = "$src = $rn" in {
  def ROTLV : FN<0x4, 0x34, (outs rnr0:$rn), (ins rnr0:$src, GR0:$amt),
                 "rotlv\t$amt, $rn",
                 [(set i32:$rn, (rotl i32:$src, i32:$amt))]>;
  def ROTRV : FN<0x4, 0x35, (outs rnr0:$rn), (ins rnr0:$src, GR0:$amt),
                 "rotrv\t$amt, $rn",
                 [(set i32:$rn, (rotr i32:$src, i32:$amt))]>;
}

//===----------------------------------------------------------------------===//
// Comparisons
//===----------------------------------------------------------------------===//

let isCompare = 1, Defs = [T] in {
  class Cmp<bits<4> op, bits<4> fn, string m, SDPatternOperator node = null_frag>
      : FNM<op, fn, (outs), (ins GPR:$rn, GPR:$rm), m#"\t$rm, $rn",
            [(set T, (node i32:$rn, i32:$rm))]>;
  def CMPHS : Cmp<0x3, 0x2, "cmp/hs", SHcmphs>;
  def CMPGE : Cmp<0x3, 0x3, "cmp/ge", SHcmpge>;
  def CMPHI : Cmp<0x3, 0x6, "cmp/hi", SHcmphi>;
  def CMPGT : Cmp<0x3, 0x7, "cmp/gt", SHcmpgt>;
  let isCommutable = 1 in {
    def CMPEQ : Cmp<0x3, 0x0, "cmp/eq", SHcmpeq>;
    def TST : Cmp<0x2, 0x8, "tst", SHtst>;
    def CMPSTR : Cmp<0x2, 0xc, "cmp/str">;
  }
  def CMPPL : FN<0x4, 0x15, (outs), (ins GPR:$rn), "cmp/pl\t$rn",
                 [(set T, (SHcmppl i32:$rn))]>;
  def CMPPZ : FN<0x4, 0x11, (outs), (ins GPR:$rn), "cmp/pz\t$rn",
                 [(set T, (SHcmppz i32:$rn))]>;
  def CMPEQI : FI<0x88, (outs), (ins GR0:$rs, simm8:$imm), "cmp/eq\t$imm, $rs",
                  [(set T, (SHcmpeq i32:$rs, simm8:$imm))]>;
  def TSTI : FI<0xc8, (outs), (ins GR0:$rs, uimm8:$imm), "tst\t$imm, $rs",
                [(set T, (SHtst i32:$rs, uimm8:$imm))]>;
}
let Defs = [T] in {
  let Uses = [T] in
  def DIV1 : ALU2<0x3, 0x4, "div1">;
  def DIV0S : FNM<0x2, 0x7, (outs), (ins GPR:$rn, GPR:$rm), "div0s\t$rm, $rn">;
  def DIV0U : F0<0x0019, "div0u">;
  def CLRT : F0<0x0008, "clrt", [(set T, (SHclrt))]>;
  def SETT : F0<0x0018, "sett">;
}

let usesCustomInserter = 1, Uses = [T] in
def SELECT : Pseudo<(outs GPR:$rd), (ins GPR:$t, GPR:$f, i32imm:$unused),
                    [(set i32:$rd, (SHselect i32:$t, i32:$f, timm:$unused, T))]>;

//===----------------------------------------------------------------------===//
// Atomics
//===----------------------------------------------------------------------===//

let mayLoad = 1, mayStore = 1, Defs = [T] in {
  let Predicates = [HasCas], Constraints = "$new = $rn" in
  def CASL : FNM<0x2, 0x3, (outs rnr0:$rn),
                 (ins mem_r0:$addr, rnr0:$rm, rnr0:$new), "cas.l\t$rm, $rn, $addr",
                 [(set i32:$rn, T, (SHcas i32:$addr, i32:$rm, i32:$new))]>;
  def TASB : FN<0x4, 0x1b, (outs), (ins mem_r:$rn), "tas.b\t$rn">;
}
// One CPU sees its own accesses in order; this only stops the compiler.
def : Pat<(atomic_fence timm, timm), (MEMBARRIER)>;

//===----------------------------------------------------------------------===//
// The FPU of the hobicom, which is a device on the bus. SHFPU turns these into
// loads and stores. Values of type float are in general registers.
//===----------------------------------------------------------------------===//

// (operation, its value for CTL, address of the FPU, operands)
class SDT_SHFpu<int n>
    : SDTypeProfile<1, !add(n, 3), !listconcat(
          [SDTCisVT<0, i32>, SDTCisVT<1, i32>, SDTCisVT<2, i32>, SDTCisVT<3, i32>],
          !foreach(i, !range(n), SDTCisVT<!add(i, 4), i32>))>;
def SHfpu1 : SDNode<"SHISD::FPU1", SDT_SHFpu<1>>;
def SHfpu2 : SDNode<"SHISD::FPU2", SDT_SHFpu<2>>;
def SHfpu3 : SDNode<"SHISD::FPU3", SDT_SHFpu<3>>;
let Size = 12 in {
  def FPU1 : Pseudo<(outs GPR:$rd), (ins i32imm:$op, GPR:$ctl, GPR:$fpu, GPR:$a),
      [(set i32:$rd, (SHfpu1 timm:$op, i32:$ctl, i32:$fpu, i32:$a))]>;
  def FPU2 : Pseudo<(outs GPR:$rd),
      (ins i32imm:$op, GPR:$ctl, GPR:$fpu, GPR:$a, GPR:$b),
      [(set i32:$rd, (SHfpu2 timm:$op, i32:$ctl, i32:$fpu, i32:$a, i32:$b))]>;
  def FPU3 : Pseudo<(outs GPR:$rd),
      (ins i32imm:$op, GPR:$ctl, GPR:$fpu, GPR:$a, GPR:$b, GPR:$c),
      [(set i32:$rd, (SHfpu3 timm:$op, i32:$ctl, i32:$fpu, i32:$a, i32:$b,
                             i32:$c))]>;
}

//===----------------------------------------------------------------------===//
// Control flow
//===----------------------------------------------------------------------===//

let isBranch = 1, isTerminator = 1, Uses = [T] in {
  class CondBr<bits<8> op, string m, list<dag> pattern = []>
      : SHInst<(outs), (ins brtarget8:$disp), m#"\t$disp", pattern> {
    bits<8> disp;
    let Inst = {op, disp};
  }
  def BT : CondBr<0x89, "bt", [(SHbt bb:$disp, T)]>;
  def BF : CondBr<0x8b, "bf", [(SHbf bb:$disp, T)]>;
  let hasDelaySlot = 1 in {
    def BTS : CondBr<0x8d, "bt/s">;
    def BFS : CondBr<0x8f, "bf/s">;
  }
}
def : InstAlias<"bt.s\t$d", (BTS brtarget8:$d), 0>;
def : InstAlias<"bf.s\t$d", (BFS brtarget8:$d), 0>;

let isBranch = 1, isTerminator = 1, isBarrier = 1, hasDelaySlot = 1 in {
  def BRA : SHInst<(outs), (ins brtarget12:$disp), "bra\t$disp", [(br bb:$disp)]> {
    bits<12> disp;
    let Inst = {0b1010, disp};
  }
  let isIndirectBranch = 1 in {
    def JMP : FM<0x4, 0x2b, (outs), (ins mem_r:$rm), "jmp\t$rm",
                 [(brind i32:$rm)]>;
    def BRAF : FM<0x0, 0x23, (outs), (ins GPR:$rm), "braf\t$rm">;
  }
}
let isCall = 1, hasDelaySlot = 1, Defs = [PR] in {
  def BSR : SHInst<(outs), (ins brtarget12:$disp), "bsr\t$disp"> {
    bits<12> disp;
    let Inst = {0b1011, disp};
  }
  def JSR : FM<0x4, 0x0b, (outs), (ins mem_r:$rm), "jsr\t$rm",
               [(SHcall i32:$rm)]>;
  def BSRF : FM<0x0, 0x03, (outs), (ins GPR:$rm), "bsrf\t$rm">;
}
let isReturn = 1, isTerminator = 1, isBarrier = 1, hasDelaySlot = 1 in {
  // The use of pr is not modelled, as if the prologue and the epilogue did it.
  def RTS : F0<0x000b, "rts", [(SHret)]>;
  let Uses = [R15], hasSideEffects = 1 in
  def RTE : F0<0x002b, "rte", [(SHrte)]>;
  // jmp @rm with the return address of this function in pr
  let isCall = 1, isCodeGenOnly = 1 in
  def TAILJMP : FM<0x4, 0x2b, (outs), (ins GPRTC:$rm), "jmp\t@$rm",
                   [(SHtailcall i32:$rm)]>;
}

let hasSideEffects = 1 in {
  def NOP : F0<0x0009, "nop"> { let hasSideEffects = 0; }
  def SLEEP : F0<0x001b, "sleep">;
  def TRAPA : FI<0xc3, (outs), (ins uimm8:$imm), "trapa\t$imm">;
  // __builtin_trap: a vector that nothing uses.
  let isTerminator = 1, isBarrier = 1, isCodeGenOnly = 1 in
  def TRAP : F0<0xc33f, "trapa\t#63", [(trap)]>;
}

let Defs = [R15], Uses = [R15], Size = 0 in {
  def ADJCALLSTACKDOWN : Pseudo<(outs), (ins i32imm:$a, i32imm:$b),
                                [(callseq_start timm:$a, timm:$b)]>;
  def ADJCALLSTACKUP : Pseudo<(outs), (ins i32imm:$a, i32imm:$b),
                              [(callseq_end timm:$a, timm:$b)]>;
}

//===----------------------------------------------------------------------===//
// System registers
//===----------------------------------------------------------------------===//

multiclass SysReg<string ld, string st, SHReg r, bits<8> ldr,
                  bits<8> stdec, bits<8> str, bits<8> ldinc8> {
  let Defs = [r] in {
    def LD_#r : FM<0x4, ldr, (outs), (ins GPR:$rm), ld#"\t$rm, "#!tolower(!cast<string>(r))>;
    let mayLoad = 1, Constraints = "$wb = $rm" in
    def LDinc_#r : FM<0x4, ldinc8, (outs GPR:$wb), (ins mem_inc:$rm),
                      ld#".l\t$rm, "#!tolower(!cast<string>(r))>;
  }
  let Uses = [r] in {
    def ST_#r : FN<0x0, str, (outs GPR:$rn), (ins),
                   st#"\t"#!tolower(!cast<string>(r))#", $rn">;
    let mayStore = 1, Constraints = "$wb = $rn" in
    def STdec_#r : FN<0x4, stdec, (outs GPR:$wb), (ins mem_dec:$rn),
                      st#".l\t"#!tolower(!cast<string>(r))#", $rn">;
  }
}
defm "" : SysReg<"lds", "sts", MACH, 0x0a, 0x02, 0x0a, 0x06>;
defm "" : SysReg<"lds", "sts", MACL, 0x1a, 0x12, 0x1a, 0x16>;
defm "" : SysReg<"lds", "sts", PR, 0x2a, 0x22, 0x2a, 0x26>;
let hasSideEffects = 1 in {
  defm "" : SysReg<"ldc", "stc", SR, 0x0e, 0x03, 0x02, 0x07>;
  defm "" : SysReg<"ldc", "stc", GBR, 0x1e, 0x13, 0x12, 0x17>;
  defm "" : SysReg<"ldc", "stc", VBR, 0x2e, 0x23, 0x22, 0x27>;
}
