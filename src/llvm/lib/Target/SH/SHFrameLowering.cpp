//===-- SHFrameLowering.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SHFrameLowering.h"
#include "SHInstrInfo.h"
#include "SHMachineFunctionInfo.h"
#include "SHSubtarget.h"
#include "llvm/CodeGen/CFIInstBuilder.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/RegisterScavenging.h"
#include "llvm/Target/TargetOptions.h"
using namespace llvm;

// Outgoing arguments are at the bottom of the frame. When there are many, the
// slot of the register scavenger would be out of reach above them.
bool SHFrameLowering::hasReservedCallFrame(const MachineFunction &MF) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  return !MFI.hasVarSizedObjects() &&
         !(MFI.isMaxCallFrameSizeComputed() && MFI.getMaxCallFrameSize() > 32);
}

bool SHFrameLowering::hasFPImpl(const MachineFunction &MF) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  return MF.getTarget().Options.DisableFramePointerElim(MF) ||
         !hasReservedCallFrame(MF) || MFI.isFrameAddressTaken() ||
         STI.getRegisterInfo()->hasStackRealignment(MF);
}

// With both a realigned and a moving stack, neither r15 nor r14 is at a known
// distance from the locals.
bool SHFrameLowering::hasBP(const MachineFunction &MF) const {
  return !hasReservedCallFrame(MF) &&
         STI.getRegisterInfo()->hasStackRealignment(MF);
}

// A large frame takes a scratch register, for which r3 is free at the beginning
// and at the end of the function.
bool SHFrameLowering::enableShrinkWrapping(const MachineFunction &MF) const {
  return !MF.getFunction().hasFnAttribute("interrupt");
}
bool SHFrameLowering::canUseAsPrologue(const MachineBasicBlock &MBB) const {
  return !MBB.isLiveIn(SH::R3);
}
bool SHFrameLowering::canUseAsEpilogue(const MachineBasicBlock &MBB) const {
  return MBB.succ_empty();
}

uint64_t SHFrameLowering::getSavedSize(const MachineFunction &MF) const {
  return MF.getInfo<SHMachineFunctionInfo>()->getVarArgsSaveSize() +
         MF.getFrameInfo().getCalleeSavedInfo().size() * 4;
}

// Leaves T alone. Without a scratch register this only uses add #imm.
void SHFrameLowering::adjustSP(MachineBasicBlock &MBB,
                               MachineBasicBlock::iterator I,
                               const DebugLoc &DL, int64_t Amount,
                               Register Scratch,
                               MachineInstr::MIFlag Flag) const {
  const SHInstrInfo &TII = *STI.getInstrInfo();
  if (Scratch && (Amount < -256 || Amount > 248)) {
    BuildMI(MBB, I, DL, TII.get(SH::MOVi32), Scratch)
        .addImm(Amount)
        .setMIFlag(Flag);
    BuildMI(MBB, I, DL, TII.get(SH::ADD), SH::R15)
        .addReg(SH::R15)
        .addReg(Scratch, RegState::Kill)
        .setMIFlag(Flag);
    return;
  }
  while (Amount) {
    int64_t Step = std::clamp<int64_t>(Amount, -128, 124);
    BuildMI(MBB, I, DL, TII.get(SH::ADDI), SH::R15)
        .addReg(SH::R15)
        .addImm(Step)
        .setMIFlag(Flag);
    Amount -= Step;
  }
}

void SHFrameLowering::emitPrologue(MachineFunction &MF,
                                   MachineBasicBlock &MBB) const {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  const SHInstrInfo &TII = *STI.getInstrInfo();
  const auto Flag = MachineInstr::FrameSetup;
  MachineBasicBlock::iterator I = MBB.begin();
  DebugLoc DL;
  bool Realign = STI.getRegisterInfo()->hasStackRealignment(MF);
  bool CFI = MF.needsFrameMoves();
  int64_t CFA = 0;
  auto SetCFA = [&](int64_t Grow) {
    CFA += Grow;
    if (CFI && Grow)
      CFIInstBuilder(MBB, I, Flag).buildDefCFAOffset(CFA);
  };

  int64_t VarArgs = MF.getInfo<SHMachineFunctionInfo>()->getVarArgsSaveSize();
  adjustSP(MBB, I, DL, -VarArgs, Register(), Flag);
  SetCFA(VarArgs);
  // The pushes.
  for (const CalleeSavedInfo &CS : MFI.getCalleeSavedInfo()) {
    assert(I->getFlag(Flag) && "a push is missing");
    ++I;
    SetCFA(4);
    if (CFI)
      CFIInstBuilder(MBB, I, Flag).buildOffset(CS.getReg(), -CFA);
  }
  auto SetFP = [&] {
    BuildMI(MBB, I, DL, TII.get(SH::MOV), FP).addReg(SH::R15).setMIFlag(Flag);
    if (CFI)
      CFIInstBuilder(MBB, I, Flag).buildDefCFARegister(FP);
  };
  if (Realign)
    SetFP();
  int64_t Locals = MFI.getStackSize() - getSavedSize(MF);
  // r3 neither carries an argument nor the address of the result.
  adjustSP(MBB, I, DL, -Locals, SH::R3, Flag);
  if (!Realign)
    SetCFA(Locals);
  if (Realign) {
    BuildMI(MBB, I, DL, TII.get(SH::MOVi32), SH::R3)
        .addImm(-int64_t(MFI.getMaxAlign().value()))
        .setMIFlag(Flag);
    BuildMI(MBB, I, DL, TII.get(SH::AND), SH::R15)
        .addReg(SH::R15)
        .addReg(SH::R3, RegState::Kill)
        .setMIFlag(Flag);
    if (hasBP(MF))
      BuildMI(MBB, I, DL, TII.get(SH::MOV), BP).addReg(SH::R15).setMIFlag(Flag);
  } else if (hasFP(MF)) {
    SetFP();
  }
}

void SHFrameLowering::emitEpilogue(MachineFunction &MF,
                                   MachineBasicBlock &MBB) const {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  const SHInstrInfo &TII = *STI.getInstrInfo();
  const auto Flag = MachineInstr::FrameDestroy;
  MachineBasicBlock::iterator End = MBB.getFirstTerminator();
  DebugLoc DL = End != MBB.end() ? End->getDebugLoc() : DebugLoc();

  // The pops are right before the terminator.
  MachineBasicBlock::iterator I = End;
  for (unsigned N = MFI.getCalleeSavedInfo().size(); N; --N) {
    --I;
    assert(I->getFlag(Flag) && "a pop is missing");
  }
  bool Realign = STI.getRegisterInfo()->hasStackRealignment(MF);
  if (Realign || !hasReservedCallFrame(MF))
    BuildMI(MBB, I, DL, TII.get(SH::MOV), SH::R15).addReg(FP).setMIFlag(Flag);
  if (!Realign) {
    // Not r0 and r1, they hold the result. A tail call can use the others.
    Register Scratch;
    for (MCPhysReg R : {SH::R3, SH::R2, SH::R1})
      if (End == MBB.end() ||
          (!End->readsRegister(R, STI.getRegisterInfo()))) {
        Scratch = R;
        break;
      }
    adjustSP(MBB, I, DL, MFI.getStackSize() - getSavedSize(MF), Scratch, Flag);
  }
  adjustSP(MBB, End, DL,
           MF.getInfo<SHMachineFunctionInfo>()->getVarArgsSaveSize(),
           Register(), Flag);
}

MachineBasicBlock::iterator SHFrameLowering::eliminateCallFramePseudoInstr(
    MachineFunction &MF, MachineBasicBlock &MBB,
    MachineBasicBlock::iterator I) const {
  if (!hasReservedCallFrame(MF)) {
    int64_t Amount = I->getOperand(0).getImm();
    if (I->getOpcode() == SH::ADJCALLSTACKDOWN)
      Amount = -Amount;
    adjustSP(MBB, I, I->getDebugLoc(), Amount, Register(),
             MachineInstr::NoFlags);
  }
  return MBB.erase(I);
}

void SHFrameLowering::determineCalleeSaves(MachineFunction &MF,
                                           BitVector &SavedRegs,
                                           RegScavenger *RS) const {
  TargetFrameLowering::determineCalleeSaves(MF, SavedRegs, RS);
  if (hasFP(MF))
    SavedRegs.set(FP);
  if (hasBP(MF))
    SavedRegs.set(BP);
  // An interrupt handler has no register for free. Keep one for the stack
  // adjustment, and for the scavenger, which prefers a free one.
  if (MF.getFunction().hasFnAttribute("interrupt") &&
      (MF.getFrameInfo().estimateStackSize(MF) > 60 ||
       STI.getRegisterInfo()->hasStackRealignment(MF)))
    SavedRegs.set(SH::R3);
}

bool SHFrameLowering::spillCalleeSavedRegisters(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
    ArrayRef<CalleeSavedInfo> CSI, const TargetRegisterInfo *) const {
  const SHInstrInfo &TII = *STI.getInstrInfo();
  DebugLoc DL;
  for (const CalleeSavedInfo &CS : CSI) {
    MCRegister Reg = CS.getReg();
    // An argument, or pr for __builtin_return_address, can be used later.
    bool LiveIn = MBB.isLiveIn(Reg);
    if (!LiveIn)
      MBB.addLiveIn(Reg);
    MachineInstrBuilder MIB;
    switch (Reg.id()) {
    case SH::PR:
      MIB = BuildMI(MBB, MI, DL, TII.get(SH::STdec_PR), SH::R15);
      break;
    case SH::MACH:
      MIB = BuildMI(MBB, MI, DL, TII.get(SH::STdec_MACH), SH::R15);
      break;
    case SH::MACL:
      MIB = BuildMI(MBB, MI, DL, TII.get(SH::STdec_MACL), SH::R15);
      break;
    default:
      MIB = BuildMI(MBB, MI, DL, TII.get(SH::MOVL_Sdec), SH::R15)
                .addReg(Reg, getKillRegState(!LiveIn));
      break;
    }
    MIB.addReg(SH::R15).setMIFlag(MachineInstr::FrameSetup);
  }
  return true;
}

bool SHFrameLowering::restoreCalleeSavedRegisters(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
    MutableArrayRef<CalleeSavedInfo> CSI, const TargetRegisterInfo *) const {
  const SHInstrInfo &TII = *STI.getInstrInfo();
  DebugLoc DL = MI != MBB.end() ? MI->getDebugLoc() : DebugLoc();
  for (const CalleeSavedInfo &CS : reverse(CSI)) {
    MCRegister Reg = CS.getReg();
    MachineInstrBuilder MIB;
    switch (Reg.id()) {
    case SH::PR:
      MIB = BuildMI(MBB, MI, DL, TII.get(SH::LDinc_PR), SH::R15);
      break;
    case SH::MACH:
      MIB = BuildMI(MBB, MI, DL, TII.get(SH::LDinc_MACH), SH::R15);
      break;
    case SH::MACL:
      MIB = BuildMI(MBB, MI, DL, TII.get(SH::LDinc_MACL), SH::R15);
      break;
    default:
      MIB = BuildMI(MBB, MI, DL, TII.get(SH::MOVL_Linc), Reg)
                .addReg(SH::R15, RegState::Define);
      break;
    }
    MIB.addReg(SH::R15).setMIFlag(MachineInstr::FrameDestroy);
  }
  return true;
}

// A store out of the reach of a displacement needs a register for the address.
// Make sure that there is a place to spill one.
void SHFrameLowering::processFunctionBeforeFrameFinalized(
    MachineFunction &MF, RegScavenger *RS) const {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  if (!RS)
    return;
  uint64_t Size = MFI.estimateStackSize(MF);
  // The arguments on the stack are above the frame.
  for (int FI = MFI.getObjectIndexBegin(); FI < 0; ++FI)
    Size = std::max<uint64_t>(Size, MFI.estimateStackSize(MF) +
                                        std::max<int64_t>(
                                            0, MFI.getObjectOffset(FI) +
                                                   MFI.getObjectSize(FI)));
  bool Need = Size > 48 || !hasReservedCallFrame(MF);
  if (!Need && Size > 8)
    for (const MachineBasicBlock &MBB : MF)
      for (const MachineInstr &MI : MBB)
        if ((MI.getOpcode() == SH::MOVB_Sri || MI.getOpcode() == SH::MOVW_Sri) &&
            MI.getOperand(1).isFI())
          Need = true;
  if (Need)
    RS->addScavengingFrameIndex(MFI.CreateSpillStackObject(4, Align(4)));
}

StackOffset
SHFrameLowering::getFrameIndexReference(const MachineFunction &MF, int FI,
                                        Register &FrameReg) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  int64_t Offset = MFI.getObjectOffset(FI); // from the incoming r15
  int64_t Size = MFI.getStackSize();

  if (STI.getRegisterInfo()->hasStackRealignment(MF)) {
    if (MFI.isFixedObjectIndex(FI)) {
      FrameReg = FP;
      return StackOffset::getFixed(Offset + int64_t(getSavedSize(MF)));
    }
    FrameReg = hasBP(MF) ? BP : MCPhysReg(SH::R15);
    return StackOffset::getFixed(Offset + Size);
  }
  FrameReg = hasReservedCallFrame(MF) ? MCPhysReg(SH::R15) : FP;
  return StackOffset::getFixed(Offset + Size);
}
