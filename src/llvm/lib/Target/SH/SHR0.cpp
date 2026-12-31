//===-- SHR0.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Passes that help the register allocator with r0, the only register that many
// instructions accept for one of their operands.
//
//===----------------------------------------------------------------------===//

#include "SH.h"
#include "SHInstrInfo.h"
#include "SHSubtarget.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/ScheduleDAGInstrs.h"
#include "llvm/CodeGen/ScheduleDAGMutation.h"
using namespace llvm;

namespace {

// Lets a value be in r0 only for the instruction that wants it there. Otherwise
// the class spreads to everything the value is made from, until an instruction has
// two such operands. The copies vanish if the value is in r0 anyway.
class SHSplitR0 : public MachineFunctionPass {
public:
  static char ID;
  SHSplitR0() : MachineFunctionPass(ID) {}
  StringRef getPassName() const override { return "SuperH R0 Splitting"; }
  bool runOnMachineFunction(MachineFunction &MF) override;
};

// The values that are in r0 follow each other. The scheduler must not mix them.
class KeepR0Order : public ScheduleDAGMutation {
public:
  void apply(ScheduleDAGInstrs *DAG) override {
    SmallVector<SUnit *, 8> Users; // of the value that is in r0
    SUnit *Def = nullptr;
    auto After = [&](SUnit &SU, SUnit *Pred) {
      if (Pred && Pred != &SU && DAG->canAddEdge(&SU, Pred))
        DAG->addEdge(&SU, SDep(Pred, SDep::Artificial));
    };
    for (SUnit &SU : DAG->SUnits) {
      const MachineInstr &MI = *SU.getInstr();
      bool Reads = false, Writes = false;
      for (const MachineOperand &MO : MI.operands()) {
        if (MO.isRegMask() && MO.clobbersPhysReg(SH::R0))
          Writes = true;
        if (!MO.isReg() || !MO.getReg())
          continue;
        Register R = MO.getReg();
        if (R.isVirtual() ? DAG->MRI.getRegClass(R) != &SH::GR0RegClass
                          : R != SH::R0)
          continue;
        (MO.isDef() ? Writes : Reads) = true;
      }
      if (Reads) {
        After(SU, Def);
        Users.push_back(&SU);
      }
      if (Writes) {
        for (SUnit *User : Users)
          After(SU, User);
        After(SU, Def);
        Users.clear();
        Def = &SU;
      }
    }
  }
};
} // namespace

std::unique_ptr<ScheduleDAGMutation> llvm::createSHKeepR0OrderMutation() {
  return std::make_unique<KeepR0Order>();
}

bool SHSplitR0::runOnMachineFunction(MachineFunction &MF) {
  MachineRegisterInfo &MRI = MF.getRegInfo();
  const SHSubtarget &STI = MF.getSubtarget<SHSubtarget>();
  const SHInstrInfo &TII = *STI.getInstrInfo();
  const SHRegisterInfo &TRI = *STI.getRegisterInfo();
  bool Changed = false;
  for (unsigned I = 0, E = MRI.getNumVirtRegs(); I != E; ++I) {
    Register R = Register::index2VirtReg(I);
    if (MRI.getRegClassOrNull(R) != &SH::GR0RegClass)
      continue;
    MRI.setRegClass(R, &SH::GPRRegClass);
    MRI.clearKillFlags(R);
    Changed = true;
  }
  for (MachineBasicBlock &MBB : MF)
    for (MachineInstr &MI : make_early_inc_range(MBB)) {
      if (MI.isDebugInstr() || MI.isCopy())
        continue;
      for (unsigned N = 0, E = MI.getNumOperands(); N != E; ++N) {
        MachineOperand &MO = MI.getOperand(N);
        if (!MO.isReg() || !MO.getReg().isVirtual() ||
            MI.getRegClassConstraint(N, &TII, &TRI) != &SH::GR0RegClass)
          continue;
        Register New = MRI.createVirtualRegister(&SH::GR0RegClass);
        if (MO.isDef())
          BuildMI(MBB, std::next(MI.getIterator()), MI.getDebugLoc(),
                  TII.get(TargetOpcode::COPY), MO.getReg())
              .addReg(New, RegState::Kill);
        else
          BuildMI(MBB, MI, MI.getDebugLoc(), TII.get(TargetOpcode::COPY), New)
              .addReg(MO.getReg());
        MO.setReg(New);
        if (MO.isUse())
          MO.setIsKill();
      }
    }
  return Changed;
}

char SHSplitR0::ID = 0;
char &llvm::SHSplitR0ID = SHSplitR0::ID;
INITIALIZE_PASS(SHSplitR0, "sh-split-r0", "SuperH R0 Splitting", false, false)
