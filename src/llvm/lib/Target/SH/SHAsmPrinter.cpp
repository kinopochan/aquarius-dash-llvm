//===-- SHAsmPrinter.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/SHInstPrinter.h"
#include "SH.h"
#include "SHTargetMachine.h"
#include "TargetInfo/SHTargetInfo.h"
#include "llvm/CodeGen/AsmPrinter.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSymbol.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/raw_ostream.h"
using namespace llvm;

#define DEBUG_TYPE "asm-printer"

namespace {
class SHAsmPrinter : public AsmPrinter {
public:
  static char ID;
  explicit SHAsmPrinter(TargetMachine &TM, std::unique_ptr<MCStreamer> Streamer)
      : AsmPrinter(TM, std::move(Streamer), ID) {}

  StringRef getPassName() const override { return "SuperH Assembly Printer"; }

  // A branch and its delay slot are a bundle.
  void emitInstruction(const MachineInstr *MI) override {
    auto I = MI->getIterator(), E = MI->getParent()->instr_end();
    do {
      if (!I->isDebugInstr() && !I->isBundle())
        emitOne(*I);
    } while (++I != E && I->isInsideBundle());
  }

  bool PrintAsmOperand(const MachineInstr *MI, unsigned OpNo,
                       const char *ExtraCode, raw_ostream &O) override {
    const MachineOperand &MO = MI->getOperand(OpNo);
    char Code = ExtraCode ? ExtraCode[0] : 0;
    switch (Code) {
    case 0:
      // As in GCC, the '#' of a constant is part of it.
      if (!MO.isReg())
        O << '#';
      break;
    case 'O': // a constant without '#'
      break;
    case 'R': // the low register of a pair, of a big endian SH
    case 'S': { // the high one
      unsigned N = OpNo + (Code == 'R');
      if (!MO.isReg() || N >= MI->getNumOperands() ||
          !MI->getOperand(N).isReg())
        return true;
      printOp(MI->getOperand(N), O);
      return false;
    }
    default:
      return AsmPrinter::PrintAsmOperand(MI, OpNo, ExtraCode, O);
    }
    printOp(MO, O);
    return false;
  }
  bool PrintAsmMemoryOperand(const MachineInstr *MI, unsigned OpNo,
                             const char *ExtraCode, raw_ostream &O) override {
    if (ExtraCode && ExtraCode[0])
      return true;
    O << '@';
    printOp(MI->getOperand(OpNo), O);
    return false;
  }

private:
  void emitOne(const MachineInstr &MI) {
    unsigned Opc = MI.getOpcode();
    if (Opc == SH::POOL_ENTRY) {
      OutStreamer->emitLabel(MI.getOperand(0).getMCSymbol());
      MCOperand Op;
      lower(MI.getOperand(1), Op);
      OutStreamer->emitValue(Op.isImm()
                                 ? MCConstantExpr::create(
                                       Op.getImm() & maskTrailingOnes<uint64_t>(
                                                           8 * MI.getOperand(2).getImm()), OutContext)
                                 : Op.getExpr(),
                             MI.getOperand(2).getImm());
      return;
    }
    if (Opc == TargetOpcode::MEMBARRIER) {
      OutStreamer->emitRawComment("MEMBARRIER");
      return;
    }
    SH_MC::verifyInstructionPredicates(Opc,
                                       getSubtargetInfo().getFeatureBits());
    MCInst Inst;
    for (const MachineOperand &MO : MI.operands()) {
      MCOperand Op;
      if (lower(MO, Op))
        Inst.addOperand(Op);
    }
    // @(0,Rn) is @Rn, for any register.
    static const unsigned Short[][2] = {
        {SH::MOVB_Lri, SH::MOVB_Lr}, {SH::MOVW_Lri, SH::MOVW_Lr},
        {SH::MOVL_Lri, SH::MOVL_Lr}, {SH::MOVB_Sri, SH::MOVB_Sr},
        {SH::MOVW_Sri, SH::MOVW_Sr}, {SH::MOVL_Sri, SH::MOVL_Sr}};
    for (auto &[Long, S] : Short)
      if (Opc == Long && Inst.getOperand(2).getImm() == 0) {
        Opc = S;
        Inst.erase(Inst.begin() + 2);
        break;
      }
    Inst.setOpcode(Opc);
    EmitToStreamer(*OutStreamer, Inst);
  }

  void printOp(const MachineOperand &MO, raw_ostream &O) {
    // In an asm statement, r0 counts as an implicit operand.
    if (MO.isReg()) {
      O << SHInstPrinter::getRegisterName(MO.getReg());
      return;
    }
    MCOperand Op;
    if (!lower(MO, Op))
      return;
    if (Op.isImm())
      O << Op.getImm();
    else
      MAI.printExpr(O, *Op.getExpr());
  }

  MCOperand symbol(const MCSymbol *Sym, int64_t Offset = 0) {
    const MCExpr *E = MCSymbolRefExpr::create(Sym, OutContext);
    if (Offset)
      E = MCBinaryExpr::createAdd(E, MCConstantExpr::create(Offset, OutContext),
                                  OutContext);
    return MCOperand::createExpr(E);
  }

  bool lower(const MachineOperand &MO, MCOperand &Op) {
    switch (MO.getType()) {
    case MachineOperand::MO_Register:
      if (MO.isImplicit())
        return false;
      Op = MCOperand::createReg(MO.getReg());
      return true;
    case MachineOperand::MO_RegisterMask:
      return false;
    case MachineOperand::MO_Immediate:
      Op = MCOperand::createImm(MO.getImm());
      return true;
    case MachineOperand::MO_MCSymbol:
      Op = symbol(MO.getMCSymbol());
      return true;
    case MachineOperand::MO_MachineBasicBlock:
      Op = symbol(MO.getMBB()->getSymbol());
      return true;
    case MachineOperand::MO_GlobalAddress:
      Op = symbol(getSymbolPreferLocal(*MO.getGlobal()), MO.getOffset());
      return true;
    case MachineOperand::MO_ExternalSymbol:
      Op = symbol(GetExternalSymbolSymbol(MO.getSymbolName()), MO.getOffset());
      return true;
    case MachineOperand::MO_BlockAddress:
      Op = symbol(GetBlockAddressSymbol(MO.getBlockAddress()), MO.getOffset());
      return true;
    case MachineOperand::MO_ConstantPoolIndex:
      Op = symbol(GetCPISymbol(MO.getIndex()), MO.getOffset());
      return true;
    case MachineOperand::MO_JumpTableIndex:
      Op = symbol(GetJTISymbol(MO.getIndex()));
      return true;
    default:
      report_fatal_error("unknown operand type");
    }
  }
};
} // namespace

char SHAsmPrinter::ID = 0;

INITIALIZE_PASS(SHAsmPrinter, "sh-asm-printer", "SuperH Assembly Printer",
                false, false)

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void LLVMInitializeSHAsmPrinter() {
  RegisterAsmPrinter<SHAsmPrinter> X(getTheSHTarget());
}
