//===-- SHFPU.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// Turns the operations of the FPU of the hobicom into accesses of its registers.
// They are what takes the time (about 5 of 23 cycles each), and the operands stay
// in the FPU after an operation. So this keeps track of what is there and does not
// write the same again.
//
#include "SH.h"
#include "SHInstrInfo.h"
#include "SHSubtarget.h"
#include "llvm/ADT/Statistic.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/IR/DiagnosticInfo.h"
#include "llvm/IR/Function.h"
using namespace llvm;

#define DEBUG_TYPE "sh-fpu"

STATISTIC(NumOps, "Number of operations");
STATISTIC(NumKept, "Number of operands that were in the FPU already");

namespace {
class SHFPU : public MachineFunctionPass {
  const SHInstrInfo *TII = nullptr;
  // The general registers with the same value as each operand register.
  uint32_t Same[3];

  static uint32_t bit(Register R) {
    return 1u << index(R);
  }
  static unsigned index(Register R) {
    static const MCPhysReg Regs[] = {
        SH::R0, SH::R1, SH::R2,  SH::R3,  SH::R4,  SH::R5,  SH::R6,  SH::R7,
        SH::R8, SH::R9, SH::R10, SH::R11, SH::R12, SH::R13, SH::R14, SH::R15};
    return find(Regs, R.asMCReg()) - std::begin(Regs);
  }
  void expand(MachineInstr &MI);

public:
  static char ID;
  SHFPU() : MachineFunctionPass(ID) {}
  StringRef getPassName() const override { return "SuperH FPU Accesses"; }
  MachineFunctionProperties getRequiredProperties() const override {
    return MachineFunctionProperties().setNoVRegs();
  }

  bool runOnMachineFunction(MachineFunction &MF) override {
    const SHSubtarget &STI = MF.getSubtarget<SHSubtarget>();
    if (!STI.hasHobicomFpu())
      return false;
    TII = STI.getInstrInfo();
    bool Changed = false;
    for (MachineBasicBlock &MBB : MF) {
      std::fill(std::begin(Same), std::end(Same), 0);
      for (MachineInstr &MI : make_early_inc_range(MBB)) {
        switch (MI.getOpcode()) {
        case SH::FPU1:
        case SH::FPU2:
        case SH::FPU3:
          if (!Changed && MF.getFunction().hasFnAttribute("interrupt"))
            MF.getFunction().getContext().diagnose(DiagnosticInfoUnsupported(
                MF.getFunction(),
                "an interrupt handler cannot use the FPU with -mhobicom-fpu",
                MI.getDebugLoc()));
          expand(MI);
          Changed = true;
          continue;
        default:
          break;
        }
        // Somebody else could use the FPU.
        if (MI.isCall() || MI.isInlineAsm() || MI.hasUnmodeledSideEffects() ||
            (MI.mayStore() && MI.hasOrderedMemoryRef())) {
          std::fill(std::begin(Same), std::end(Same), 0);
          continue;
        }
        uint32_t Defs = 0;
        for (const MachineOperand &MO : MI.all_defs())
          if (SH::GPRRegClass.contains(MO.getReg()))
            Defs |= bit(MO.getReg());
        for (uint32_t &S : Same) {
          bool Copy = MI.getOpcode() == SH::MOV &&
                      (S & bit(MI.getOperand(1).getReg()));
          S &= ~Defs;
          if (Copy)
            S |= Defs;
        }
      }
    }
    return Changed;
  }
};
} // namespace

void SHFPU::expand(MachineInstr &MI) {
  MachineBasicBlock &MBB = *MI.getParent();
  DebugLoc DL = MI.getDebugLoc();
  Register Dst = MI.getOperand(0).getReg();
  unsigned Op = MI.getOperand(1).getImm();
  Register Ctl = MI.getOperand(2).getReg(), Base = MI.getOperand(3).getReg();
  SmallVector<Register, 3> Args;
  for (unsigned I = 4, E = MI.getNumExplicitOperands(); I != E; ++I)
    Args.push_back(MI.getOperand(I).getReg());

  // The first two of an addition, a multiplication, or a*b+c. The two results are
  // the same except for which NaN of two it is, and there is only one here.
  bool Commutes = Op == 0 || Op == 2 || (Op >= 5 && Op <= 8);
  if (Commutes) {
    auto Known = [&](unsigned A, unsigned B) {
      return bool(Same[0] & bit(Args[A])) + bool(Same[1] & bit(Args[B]));
    };
    if (Known(1, 0) > Known(0, 1))
      std::swap(Args[0], Args[1]);
  }
  auto Write = [&](Register R, unsigned Offset) {
    BuildMI(MBB, MI, DL, TII->get(SH::MOVL_Sri))
        .addReg(R)
        .addReg(Base)
        .addImm(Offset);
  };
  for (unsigned I = 0; I != Args.size(); ++I) {
    if (Same[I] & bit(Args[I])) {
      ++NumKept;
      continue;
    }
    Write(Args[I], 4 * I);
    Same[I] = bit(Args[I]);
  }
  Write(Ctl, 12);
  // Waits for the result.
  BuildMI(MBB, MI, DL, TII->get(SH::MOVL_Lri), Dst).addReg(Base).addImm(16);
  for (uint32_t &S : Same)
    S &= ~bit(Dst);
  ++NumOps;
  MI.eraseFromParent();
}

char SHFPU::ID = 0;

INITIALIZE_PASS(SHFPU, DEBUG_TYPE, "SuperH FPU Accesses", false, false)

FunctionPass *llvm::createSHFPUPass() { return new SHFPU(); }
