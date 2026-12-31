//===-- SHMCTargetDesc.cpp - SuperH ----------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SHMCTargetDesc.h"
#include "SHInstPrinter.h"
#include "SHMCAsmInfo.h"
#include "TargetInfo/SHTargetInfo.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/MC/MCDwarf.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCELFStreamer.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCInstrAnalysis.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
using namespace llvm;

#define GET_INSTRINFO_MC_DESC
#define ENABLE_INSTR_PREDICATE_VERIFIER
#include "SHGenInstrInfo.inc"

#define GET_SUBTARGETINFO_MC_DESC
#include "SHGenSubtargetInfo.inc"

#define GET_REGINFO_MC_DESC
#include "SHGenRegisterInfo.inc"

static MCInstrInfo *createSHMCInstrInfo() {
  MCInstrInfo *X = new MCInstrInfo();
  InitSHMCInstrInfo(X);
  return X;
}

static MCRegisterInfo *createSHMCRegisterInfo(const Triple &TT) {
  MCRegisterInfo *X = new MCRegisterInfo();
  InitSHMCRegisterInfo(X, SH::PR);
  return X;
}

static MCAsmInfo *createSHMCAsmInfo(const MCRegisterInfo &MRI,
                                        const Triple &TT,
                                        const MCTargetOptions &Options) {
  MCAsmInfo *MAI = new SHMCAsmInfo(TT, Options);
  MAI->addInitialFrameState(MCCFIInstruction::cfiDefCfa(
      nullptr, MRI.getDwarfRegNum(SH::R15, true), 0));
  return MAI;
}

static MCSubtargetInfo *
createSHMCSubtargetInfo(const Triple &TT, StringRef CPU, StringRef FS) {
  if (CPU.empty())
    CPU = "sh2";
  return createSHMCSubtargetInfoImpl(TT, CPU, /*TuneCPU=*/CPU, FS);
}

static MCInstPrinter *createSHMCInstPrinter(const Triple &T,
                                                unsigned SyntaxVariant,
                                                const MCAsmInfo &MAI,
                                                const MCInstrInfo &MII,
                                                const MCRegisterInfo &MRI) {
  return SyntaxVariant == 0 ? new SHInstPrinter(MAI, MII, MRI) : nullptr;
}

namespace {
class SHMCInstrAnalysis : public MCInstrAnalysis {
public:
  explicit SHMCInstrAnalysis(const MCInstrInfo *Info)
      : MCInstrAnalysis(Info) {}

  bool evaluateBranch(const MCInst &Inst, uint64_t Addr, uint64_t Size,
                      uint64_t &Target) const override {
    const MCInstrDesc &Desc = Info->get(Inst.getOpcode());
    for (unsigned I = 0, E = Inst.getNumOperands(); I != E; ++I)
      if (I < Desc.getNumOperands() &&
          Desc.operands()[I].OperandType == MCOI::OPERAND_PCREL &&
          Inst.getOperand(I).isImm()) {
        Target = Addr + 4 + Inst.getOperand(I).getImm();
        return true;
      }
    return false;
  }
};
} // namespace

static MCInstrAnalysis *createSHInstrAnalysis(const MCInstrInfo *Info) {
  return new SHMCInstrAnalysis(Info);
}

static MCTargetStreamer *createSHObjectTargetStreamer(MCStreamer &S,
                                                      const MCSubtargetInfo &) {
  // GNU ld refuses to mix objects without a machine with SH-2 ones.
  static_cast<MCELFStreamer &>(S).getWriter().setELFHeaderEFlags(ELF::EF_SH2);
  return new MCTargetStreamer(S);
}

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeSHTargetMC() {
  Target &T = getTheSHTarget();
  TargetRegistry::RegisterMCAsmInfo(T, createSHMCAsmInfo);
  TargetRegistry::RegisterMCInstrInfo(T, createSHMCInstrInfo);
  TargetRegistry::RegisterMCRegInfo(T, createSHMCRegisterInfo);
  TargetRegistry::RegisterMCSubtargetInfo(T, createSHMCSubtargetInfo);
  TargetRegistry::RegisterMCInstPrinter(T, createSHMCInstPrinter);
  TargetRegistry::RegisterMCInstrAnalysis(T, createSHInstrAnalysis);
  TargetRegistry::RegisterMCCodeEmitter(T, createSHMCCodeEmitter);
  TargetRegistry::RegisterObjectTargetStreamer(T, createSHObjectTargetStreamer);
  TargetRegistry::RegisterMCAsmBackend(T, createSHAsmBackend);
}
