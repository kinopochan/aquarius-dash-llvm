//===-- SHAsmParser.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/SHMCAsmInfo.h"
#include "MCTargetDesc/SHMCTargetDesc.h"
#include "TargetInfo/SHTargetInfo.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCParser/AsmLexer.h"
#include "llvm/MC/MCParser/MCAsmParser.h"
#include "llvm/MC/MCParser/MCParsedAsmOperand.h"
#include "llvm/MC/MCParser/MCTargetAsmParser.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Casting.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/raw_ostream.h"
using namespace llvm;

#define DEBUG_TYPE "sh-asm-parser"

static const char *getSubtargetFeatureName(uint64_t Val);

namespace {

struct SHOperand : public MCParsedAsmOperand {
  enum KindTy {
    Token,
    Register,
    Immediate, // #expr
    Label,     // expr, or @(expr,pc) if PCDisp
    MemR,      // @Rn
    MemInc,    // @Rn+
    MemDec,    // @-Rn
    MemRR,     // @(r0,Rn)
    MemRI,     // @(expr,Rn)
    MemGBR,    // @(expr,gbr)
  } Kind;
  SMLoc Start, End;
  StringRef Tok;
  MCRegister Reg;
  const MCExpr *Imm = nullptr;
  bool PCDisp = false;

  SHOperand(KindTy K, SMLoc S, SMLoc E) : Kind(K), Start(S), End(E) {}

  static std::unique_ptr<SHOperand> createToken(StringRef T, SMLoc S) {
    auto Op = std::make_unique<SHOperand>(Token, S, S);
    Op->Tok = T;
    return Op;
  }
  static std::unique_ptr<SHOperand> create(KindTy K, MCRegister R,
                                           const MCExpr *V, SMLoc S, SMLoc E) {
    auto Op = std::make_unique<SHOperand>(K, S, E);
    Op->Reg = R;
    Op->Imm = V;
    return Op;
  }

  bool isToken() const override { return Kind == Token; }
  bool isReg() const override { return Kind == Register; }
  bool isImm() const override { return Kind == Immediate; }
  bool isMem() const override { return Kind >= MemR; }
  SMLoc getStartLoc() const override { return Start; }
  SMLoc getEndLoc() const override { return End; }
  MCRegister getReg() const override { return Reg; }
  StringRef getToken() const { return Tok; }

  std::optional<int64_t> constant() const {
    int64_t V;
    if (!Imm || !Imm->evaluateAsAbsolute(V))
      return std::nullopt;
    return V;
  }
  // GNU as takes both #-1 and #255 for a signed immediate.
  bool isSImm8() const {
    auto V = constant();
    return Kind == Immediate && V && *V >= -128 && *V <= 255;
  }
  bool isUImm8() const {
    auto V = constant();
    return Kind == Immediate && V && *V >= -128 && *V <= 255;
  }
  bool isDisp(KindTy K, int64_t Max, int64_t Scale) const {
    auto V = constant();
    return Kind == K && V && *V >= 0 && *V <= Max * Scale && *V % Scale == 0;
  }
  bool isAnyGPR() const {
    return Kind == Register &&
           SHMCRegisterClasses[SH::GPRRegClassID].contains(Reg);
  }
  bool isMemR() const { return Kind == MemR; }
  bool isMemInc() const { return Kind == MemInc; }
  bool isMemDec() const { return Kind == MemDec; }
  bool isMemRR() const { return Kind == MemRR; }
  bool isMemRI1() const { return isDisp(MemRI, 15, 1); }
  bool isMemRI2() const { return isDisp(MemRI, 15, 2); }
  bool isMemRI4() const { return isDisp(MemRI, 15, 4); }
  bool isMemGBR1() const { return isDisp(MemGBR, 255, 1); }
  bool isMemGBR2() const { return isDisp(MemGBR, 255, 2); }
  bool isMemGBR4() const { return isDisp(MemGBR, 255, 4); }
  bool isBranchTarget() const { return Kind == Label && !PCDisp; }
  bool isBrTarget8() const { return isBranchTarget(); }
  bool isBrTarget12() const { return isBranchTarget(); }
  bool isPCRel2() const { return PCDisp ? isDisp(Label, 255, 2) : Kind == Label; }
  bool isPCRel4() const { return PCDisp ? isDisp(Label, 255, 4) : Kind == Label; }

  void addExpr(MCInst &Inst) const {
    if (auto V = constant(); V && (Kind != Label || PCDisp)) {
      // The encoding only keeps the low 8 bits; have one form of each value.
      if (Kind == Immediate)
        V = Inst.getOpcode() == SH::MOVI || Inst.getOpcode() == SH::ADDI ||
                    Inst.getOpcode() == SH::CMPEQI
                ? SignExtend64<8>(*V)
                : *V & 0xff;
      return Inst.addOperand(MCOperand::createImm(*V));
    }
    Inst.addOperand(MCOperand::createExpr(Imm));
  }
  void addRegOperands(MCInst &Inst, unsigned) const {
    Inst.addOperand(MCOperand::createReg(Reg));
  }
  void addImmOperands(MCInst &Inst, unsigned) const { addExpr(Inst); }
  void addMemROperands(MCInst &Inst, unsigned) const { addRegOperands(Inst, 1); }
  void addMemIncOperands(MCInst &Inst, unsigned) const {
    addRegOperands(Inst, 1);
  }
  void addMemDecOperands(MCInst &Inst, unsigned) const {
    addRegOperands(Inst, 1);
  }
  void addMemRROperands(MCInst &Inst, unsigned) const {
    addRegOperands(Inst, 1);
    Inst.addOperand(MCOperand::createReg(SH::R0));
  }
  void addRI(MCInst &Inst) const {
    addRegOperands(Inst, 1);
    addExpr(Inst);
  }
  void addMemRI1Operands(MCInst &Inst, unsigned) const { addRI(Inst); }
  void addMemRI2Operands(MCInst &Inst, unsigned) const { addRI(Inst); }
  void addMemRI4Operands(MCInst &Inst, unsigned) const { addRI(Inst); }
  void addMemGBR1Operands(MCInst &Inst, unsigned) const { addExpr(Inst); }
  void addMemGBR2Operands(MCInst &Inst, unsigned) const { addExpr(Inst); }
  void addMemGBR4Operands(MCInst &Inst, unsigned) const { addExpr(Inst); }

  void print(raw_ostream &O, const MCAsmInfo &MAI) const override {
    O << "<" << unsigned(Kind) << " " << Tok << " " << Reg.id() << " ";
    if (Imm)
      MAI.printExpr(O, *Imm);
    O << ">";
  }
};

class SHAsmParser : public MCTargetAsmParser {
#define GET_ASSEMBLER_HEADER
#include "SHGenAsmMatcher.inc"

  static MCRegister matchReg(StringRef Name) {
    return StringSwitch<MCRegister>(Name.lower())
        .Case("r0", SH::R0)
        .Case("r1", SH::R1)
        .Case("r2", SH::R2)
        .Case("r3", SH::R3)
        .Case("r4", SH::R4)
        .Case("r5", SH::R5)
        .Case("r6", SH::R6)
        .Case("r7", SH::R7)
        .Case("r8", SH::R8)
        .Case("r9", SH::R9)
        .Case("r10", SH::R10)
        .Case("r11", SH::R11)
        .Case("r12", SH::R12)
        .Case("r13", SH::R13)
        .Case("r14", SH::R14)
        .Case("r15", SH::R15)
        .Default(MCRegister());
  }

  static MCRegister matchSystemReg(StringRef Name) {
    return StringSwitch<MCRegister>(Name.lower())
        .Case("mach", SH::MACH)
        .Case("macl", SH::MACL)
        .Case("pr", SH::PR)
        .Case("sr", SH::SR)
        .Case("gbr", SH::GBR)
        .Case("vbr", SH::VBR)
        .Default(MCRegister());
  }

  ParseStatus tryParseRegister(MCRegister &Reg, SMLoc &StartLoc,
                               SMLoc &EndLoc) override {
    const AsmToken &T = getTok();
    StartLoc = T.getLoc();
    EndLoc = T.getEndLoc();
    if (T.isNot(AsmToken::Identifier) || !(Reg = matchReg(T.getString())))
      return ParseStatus::NoMatch;
    Lex();
    return ParseStatus::Success;
  }
  bool parseRegister(MCRegister &Reg, SMLoc &StartLoc, SMLoc &EndLoc) override {
    if (!tryParseRegister(Reg, StartLoc, EndLoc).isSuccess()) {
      // For .cfi_offset and the like.
      if (getTok().is(AsmToken::Identifier)) {
        Reg = matchSystemReg(getTok().getString());
        if (Reg) {
          Lex();
          return false;
        }
      }
      return Error(StartLoc, "invalid register name");
    }
    return false;
  }

  bool isId(StringRef S) {
    return getTok().is(AsmToken::Identifier) &&
           getTok().getString().equals_insensitive(S);
  }

  // After the "@".
  bool parseMem(OperandVector &Operands, SMLoc S) {
    MCRegister Reg;
    SMLoc B, E;
    auto Add = [&](SHOperand::KindTy K, const MCExpr *V = nullptr) {
      Operands.push_back(SHOperand::create(K, Reg, V, S, getTok().getLoc()));
    };
    if (parseOptionalToken(AsmToken::Minus)) {
      if (parseRegister(Reg, B, E))
        return true;
      Add(SHOperand::MemDec);
      return false;
    }
    if (!parseOptionalToken(AsmToken::LParen)) {
      if (parseRegister(Reg, B, E))
        return true;
      Add(parseOptionalToken(AsmToken::Plus) ? SHOperand::MemInc
                                             : SHOperand::MemR);
      return false;
    }
    if (tryParseRegister(Reg, B, E).isSuccess()) { // @(r0,Rn) or @(r0,gbr)
      if (parseToken(AsmToken::Comma, "expected ','"))
        return true;
      if (Reg == SH::R0 && isId("gbr")) {
        Lex();
        Operands.push_back(SHOperand::createToken("@(r0", S));
        Operands.push_back(SHOperand::createToken("gbr)", S));
      } else {
        MCRegister First = Reg;
        if (parseRegister(Reg, B, E))
          return true;
        if (First != SH::R0) { // GNU as takes @(Rn,r0) too
          if (Reg != SH::R0)
            return Error(S, "one of the two registers must be r0");
          Reg = First;
        }
        Add(SHOperand::MemRR);
      }
      return parseToken(AsmToken::RParen, "expected ')'");
    }
    const MCExpr *Disp;
    parseOptionalToken(AsmToken::Hash);
    if (getParser().parseExpression(Disp) ||
        parseToken(AsmToken::Comma, "expected ','"))
      return true;
    if (isId("pc")) {
      Lex();
      Add(SHOperand::Label, Disp);
      static_cast<SHOperand &>(*Operands.back()).PCDisp =
          isa<MCConstantExpr>(Disp);
    } else if (isId("gbr")) {
      Lex();
      Add(SHOperand::MemGBR, Disp);
    } else {
      if (parseRegister(Reg, B, E))
        return true;
      Add(SHOperand::MemRI, Disp);
    }
    return parseToken(AsmToken::RParen, "expected ')'");
  }

  bool parseOperand(OperandVector &Operands) {
    MCRegister Reg;
    SMLoc S = getTok().getLoc(), B, E;
    if (parseOptionalToken(AsmToken::At))
      return parseMem(Operands, S);
    const MCExpr *V;
    if (parseOptionalToken(AsmToken::Hash)) {
      if (getParser().parseExpression(V))
        return true;
      Operands.push_back(SHOperand::create(SHOperand::Immediate, MCRegister(),
                                           V, S, getTok().getLoc()));
      return false;
    }
    if (tryParseRegister(Reg, B, E).isSuccess()) {
      Operands.push_back(
          SHOperand::create(SHOperand::Register, Reg, nullptr, B, E));
      return false;
    }
    if (getTok().is(AsmToken::Identifier) &&
        (Reg = matchSystemReg(getTok().getString()))) {
      Operands.push_back(SHOperand::create(SHOperand::Register, Reg, nullptr, S,
                                           getTok().getEndLoc()));
      Lex();
      return false;
    }
    if (getParser().parseExpression(V))
      return true;
    Operands.push_back(SHOperand::create(SHOperand::Label, MCRegister(), V, S,
                                         getTok().getLoc()));
    return false;
  }

  bool parseInstruction(ParseInstructionInfo &, StringRef Name, SMLoc NameLoc,
                        OperandVector &Operands) override {
    // cmp/eq, bt/s and so on are three tokens.
    std::string M = Name.lower();
    if (getTok().is(AsmToken::Slash)) {
      Lex();
      if (getTok().isNot(AsmToken::Identifier))
        return TokError("unexpected token");
      M += "/" + getTok().getString().lower();
      Lex();
    }
    Operands.push_back(
        SHOperand::createToken(getContext().allocateString(M), NameLoc));
    if (parseOptionalToken(AsmToken::EndOfStatement))
      return false;
    do {
      if (parseOperand(Operands))
        return true;
    } while (parseOptionalToken(AsmToken::Comma));
    return parseToken(AsmToken::EndOfStatement, "unexpected token");
  }

  bool matchAndEmitInstruction(SMLoc IDLoc, unsigned &Opcode,
                               OperandVector &Operands, MCStreamer &Out,
                               uint64_t &ErrorInfo,
                               bool MatchingInlineAsm) override {
    MCInst Inst;
    FeatureBitset Missing;
    switch (MatchInstructionImpl(Operands, Inst, ErrorInfo, Missing,
                                 MatchingInlineAsm)) {
    case Match_Success:
      Inst.setLoc(IDLoc);
      Opcode = Inst.getOpcode();
      Out.emitInstruction(Inst, getSTI());
      return false;
    case Match_MissingFeature: {
      std::string Msg = "instruction requires:";
      for (unsigned I = 0, E = Missing.size(); I != E; ++I)
        if (Missing[I])
          Msg += std::string(" ") + getSubtargetFeatureName(I);
      return Error(IDLoc, Msg);
    }
    case Match_MnemonicFail:
      return Error(IDLoc, "unrecognized instruction mnemonic");
    default: {
      SMLoc Loc = IDLoc;
      if (ErrorInfo != ~0ULL) {
        if (ErrorInfo >= Operands.size())
          return Error(IDLoc, "too few operands for instruction");
        SMLoc L = Operands[ErrorInfo]->getStartLoc();
        if (L.isValid())
          Loc = L;
      }
      return Error(Loc, "invalid operand for instruction");
    }
    }
  }

  ParseStatus parseDirective(AsmToken ID) override {
    unsigned Size = StringSwitch<unsigned>(ID.getString())
                        .Cases({".word", ".uaword"}, 2)
                        .Case(".ualong", 4)
                        .Default(0);
    if (!Size)
      return ParseStatus::NoMatch;
    return parseMany([&]() -> bool {
      const MCExpr *V;
      SMLoc L = getTok().getLoc();
      if (getParser().parseExpression(V))
        return true;
      if (const auto *C = dyn_cast<MCConstantExpr>(V)) {
        if (!isUIntN(8 * Size, C->getValue()) &&
            !isIntN(8 * Size, C->getValue()))
          return Error(L, "out of range literal value");
        getStreamer().emitIntValue(C->getValue(), Size);
      } else {
        getStreamer().emitValue(V, Size, L);
      }
      return false;
    });
  }

public:
  enum SHMatchResultTy {
    Match_Dummy = FIRST_TARGET_MATCH_RESULT_TY,
#define GET_OPERAND_DIAGNOSTIC_TYPES
#include "SHGenAsmMatcher.inc"
#undef GET_OPERAND_DIAGNOSTIC_TYPES
  };

  SHAsmParser(const MCSubtargetInfo &STI, MCAsmParser &Parser,
              const MCInstrInfo &MII)
      : MCTargetAsmParser(STI, MII) {
    MCAsmParserExtension::Initialize(Parser);
    setAvailableFeatures(ComputeAvailableFeatures(STI.getFeatureBits()));
  }
};

} // namespace

#define GET_REGISTER_MATCHER
#define GET_MATCHER_IMPLEMENTATION
#define GET_SUBTARGET_FEATURE_NAME
#include "SHGenAsmMatcher.inc"

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void LLVMInitializeSHAsmParser() {
  RegisterMCAsmParser<SHAsmParser> X(getTheSHTarget());
}
