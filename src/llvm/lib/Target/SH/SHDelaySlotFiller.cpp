//===-- SHDelaySlotFiller.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// Puts an instruction from above a branch, or else a nop, into its delay slot.
// bt and bf only become bt/s and bf/s if there is something useful to put.
//
#include "SH.h"
#include "SHInstrInfo.h"
#include "SHSubtarget.h"
#include "llvm/ADT/Statistic.h"
#include "llvm/CodeGen/LiveRegUnits.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineInstrBundle.h"
using namespace llvm;

#define DEBUG_TYPE "sh-delay-slot-filler"

STATISTIC(NumFilled, "Number of delay slots filled");
STATISTIC(NumNops, "Number of delay slots with a nop");

namespace {
class SHDelaySlotFiller : public MachineFunctionPass {
  const SHInstrInfo *TII = nullptr;
  const TargetRegisterInfo *TRI = nullptr;

public:
  static char ID;
  SHDelaySlotFiller() : MachineFunctionPass(ID) {}
  StringRef getPassName() const override { return "SuperH Delay Slot Filler"; }
  MachineFunctionProperties getRequiredProperties() const override {
    return MachineFunctionProperties().setNoVRegs();
  }

  bool runOnMachineFunction(MachineFunction &MF) override {
    TII = MF.getSubtarget<SHSubtarget>().getInstrInfo();
    TRI = &TII->getRegisterInfo();
    bool Search = !skipFunction(MF.getFunction()) &&
                  MF.getTarget().getOptLevel() != CodeGenOptLevel::None;
    bool Changed = false;
    for (MachineBasicBlock &MBB : MF)
      for (auto I = MBB.begin(); I != MBB.end(); ++I)
        Changed |= fill(MBB, I, Search);
    return Changed;
  }

private:
  static bool canBeInSlot(const MachineInstr &MI) {
    switch (MI.getOpcode()) {
    case SH::MOVW_PC:
    case SH::MOVL_PC:
    case SH::MOVA:
    // One of these in a slot is legal, but not worth being the first to try.
    case SH::DIVU:
    case SH::DIVS:
    case SH::CASL:
    case SH::TASB:
    case SH::MACL_inc:
    case SH::MACW_inc:
      return false;
    default:
      return !MI.isPseudo() && !MI.isInlineAsm() && !MI.isCall() &&
             !MI.isTerminator() && !MI.isPosition() &&
             !MI.hasUnmodeledSideEffects() && MI.getDesc().getSize() == 2;
    }
  }

  // Finds an instruction that can move down past the ones after it.
  MachineBasicBlock::iterator find(MachineBasicBlock &MBB,
                                   MachineBasicBlock::iterator Br) {
    LiveRegUnits Defs(*TRI), Uses(*TRI); // of what is in between
    // The branch. The registers of the arguments and the result are only used
    // after the slot.
    for (const MachineOperand &MO : Br->explicit_operands())
      if (MO.isReg() && MO.getReg())
        Uses.addReg(MO.getReg());
    if (Br->getOpcode() == SH::BT || Br->getOpcode() == SH::BF)
      Uses.addReg(SH::T);
    if (Br->isCall() || Br->isReturn()) {
      Defs.addReg(SH::PR);
      Uses.addReg(SH::PR);
    }
    bool Load = false, Store = false;
    unsigned Limit = 16;
    for (auto I = Br; I != MBB.begin() && Limit;) {
      --I;
      if (I->isDebugInstr())
        continue;
      if (!I->isKill() && !I->isImplicitDef())
        --Limit;
      if (I->isBundle() || I->isBundledWithSucc() || I->isCall() ||
          I->isTerminator() || I->isPosition() || I->isInlineAsm() ||
          I->hasUnmodeledSideEffects())
        return MBB.end();
      bool Mem = I->mayLoadOrStore();
      bool Ordered = Mem && I->hasOrderedMemoryRef();
      bool Ok = canBeInSlot(*I) && !(I->mayStore() && (Load || Store)) &&
                !(I->mayLoad() && Store) && !(Ordered && (Load || Store));
      for (const MachineOperand &MO : I->operands()) {
        if (!Ok)
          break;
        if (!MO.isReg() || !MO.getReg() || MO.isUndef())
          continue;
        if (MO.isDef() ? !Defs.available(MO.getReg()) ||
                             !Uses.available(MO.getReg())
                       : !Defs.available(MO.getReg()))
          Ok = false;
      }
      if (Ok)
        return I;
      Load |= I->mayLoad();
      Store |= I->mayStore() || Ordered;
      for (const MachineOperand &MO : I->operands())
        if (MO.isReg() && MO.getReg())
          (MO.isDef() ? Defs : Uses).addReg(MO.getReg());
    }
    return MBB.end();
  }

  bool fill(MachineBasicBlock &MBB, MachineBasicBlock::iterator I,
            bool Search) {
    unsigned Opc = I->getOpcode();
    bool Cond = Opc == SH::BT || Opc == SH::BF;
    if (!Cond && (!I->hasDelaySlot() || I->isBundledWithSucc()))
      return false;
    MachineBasicBlock::iterator Slot = MBB.end();
    // The SH-2 takes sr and pc from the stack during rte.
    if (Search && Opc != SH::RTE)
      Slot = find(MBB, I);
    if (Slot == MBB.end()) {
      if (Cond)
        return false;
      BuildMI(MBB, std::next(I), I->getDebugLoc(), TII->get(SH::NOP));
      ++NumNops;
    } else {
      // Kill flags are of no use any more, and could be wrong now.
      for (auto J = Slot; J != std::next(I); ++J)
        for (MachineOperand &MO : J->operands())
          if (MO.isReg() && MO.isUse())
            MO.setIsKill(false);
      // The arguments and the result are used after the slot, not by the branch.
      for (MachineOperand &MO : I->implicit_operands())
        if (MO.isReg() && MO.isUse() &&
            Slot->definesRegister(MO.getReg(), TRI))
          MO.setIsUndef();
      MBB.splice(std::next(I), &MBB, Slot);
      if (Cond)
        I->setDesc(TII->get(Opc == SH::BT ? SH::BTS : SH::BFS));
      ++NumFilled;
    }
    MIBundleBuilder(MBB, I, std::next(I, 2));
    return true;
  }
};
} // namespace

char SHDelaySlotFiller::ID = 0;

INITIALIZE_PASS(SHDelaySlotFiller, DEBUG_TYPE, "SuperH Delay Slot Filler",
                false, false)

FunctionPass *llvm::createSHDelaySlotFillerPass() {
  return new SHDelaySlotFiller();
}
