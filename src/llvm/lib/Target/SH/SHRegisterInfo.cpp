//===-- SHRegisterInfo.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SHRegisterInfo.h"
#include "SH.h"
#include "SHFrameLowering.h"
#include "SHInstrInfo.h"
#include "SHSubtarget.h"
#include "llvm/ADT/BitVector.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"

#define GET_REGINFO_TARGET_DESC
#include "SHGenRegisterInfo.inc"

using namespace llvm;

SHRegisterInfo::SHRegisterInfo() : SHGenRegisterInfo(SH::PR) {}

const uint16_t *
SHRegisterInfo::getCalleeSavedRegs(const MachineFunction *MF) const {
  return MF->getFunction().hasFnAttribute("interrupt") ? CSR_Interrupt_SaveList
                                                       : CSR_SaveList;
}

const uint32_t *SHRegisterInfo::getCallPreservedMask(const MachineFunction &,
                                                     CallingConv::ID) const {
  return CSR_RegMask;
}

BitVector SHRegisterInfo::getReservedRegs(const MachineFunction &MF) const {
  const SHFrameLowering *TFI = MF.getSubtarget<SHSubtarget>().getFrameLowering();
  BitVector Reserved(getNumRegs());
  Reserved.set(SH::R15);
  Reserved.set(SH::SR);
  Reserved.set(SH::GBR);
  Reserved.set(SH::VBR);
  if (TFI->hasFP(MF))
    Reserved.set(SHFrameLowering::FP);
  if (TFI->hasBP(MF))
    Reserved.set(SHFrameLowering::BP);
  return Reserved;
}

// T can be saved in a general register, with movt and cmp/pl.
const TargetRegisterClass *
SHRegisterInfo::getCrossCopyRegClass(const TargetRegisterClass *RC) const {
  return RC == &SH::TRRegClass ? &SH::GPRRegClass : RC;
}

// r0 is needed all the time. Do not give it to values that could be elsewhere.
bool SHRegisterInfo::shouldCoalesce(MachineInstr *,
                                    const TargetRegisterClass *SrcRC, unsigned,
                                    const TargetRegisterClass *DstRC, unsigned,
                                    const TargetRegisterClass *NewRC,
                                    LiveIntervals &) const {
  return NewRC != &SH::GR0RegClass || SrcRC == DstRC;
}

Register SHRegisterInfo::getFrameRegister(const MachineFunction &MF) const {
  return MF.getSubtarget<SHSubtarget>().getFrameLowering()->hasFP(MF)
             ? SHFrameLowering::FP
             : SH::R15;
}

bool SHRegisterInfo::eliminateFrameIndex(MachineBasicBlock::iterator II,
                                         int SPAdj, unsigned FIOperandNum,
                                         RegScavenger *) const {
  MachineInstr &MI = *II;
  MachineBasicBlock &MBB = *MI.getParent();
  MachineFunction &MF = *MBB.getParent();
  const SHSubtarget &ST = MF.getSubtarget<SHSubtarget>();
  const SHInstrInfo &TII = *ST.getInstrInfo();
  DebugLoc DL = MI.getDebugLoc();

  Register FrameReg;
  int64_t Offset =
      ST.getFrameLowering()
          ->getFrameIndexReference(MF, MI.getOperand(FIOperandNum).getIndex(),
                                   FrameReg)
          .getFixed();
  assert(SPAdj == 0 && "r14 is the base if r15 moves");
  if (MI.isDebugValue()) {
    MI.getOperand(FIOperandNum).ChangeToRegister(FrameReg, false);
    return false;
  }
  MachineOperand &Imm = MI.getOperand(FIOperandNum + 1);
  Offset += Imm.getImm();

  // Reg = FrameReg + Offset. This leaves T alone.
  auto Address = [&](Register Reg) {
    if (Offset >= -256 && Offset <= 254) {
      BuildMI(MBB, II, DL, TII.get(SH::MOV), Reg).addReg(FrameReg);
      for (int64_t Left = Offset; Left;) {
        int64_t Step = std::clamp<int64_t>(Left, -128, 127);
        BuildMI(MBB, II, DL, TII.get(SH::ADDI), Reg).addReg(Reg).addImm(Step);
        Left -= Step;
      }
      return;
    }
    BuildMI(MBB, II, DL, TII.get(SH::MOVi32), Reg).addImm(Offset);
    BuildMI(MBB, II, DL, TII.get(SH::ADD), Reg).addReg(Reg).addReg(FrameReg);
  };

  unsigned Opc = MI.getOpcode();
  unsigned Scale = 4;
  switch (Opc) {
  case SH::LEA_FI:
    Address(MI.getOperand(0).getReg());
    MI.eraseFromParent();
    return true;
  case SH::MOVB_Lri:
  case SH::MOVB_Sri:
    Scale = 1;
    break;
  case SH::MOVW_Lri:
  case SH::MOVW_Sri:
    Scale = 2;
    break;
  case SH::MOVL_Lri:
  case SH::MOVL_Sri:
    break;
  default:
    report_fatal_error("unexpected use of a stack slot");
  }

  if (Offset >= 0 && Offset <= 15 * Scale && Offset % Scale == 0) {
    MI.getOperand(FIOperandNum).ChangeToRegister(FrameReg, false);
    Imm.ChangeToImmediate(Offset);
    return false;
  }
  // Too far. A load can compute the address in its own result register.
  Register Tmp = MI.mayLoad()
                     ? MI.getOperand(0).getReg()
                     : MF.getRegInfo().createVirtualRegister(&SH::GPRRegClass);
  Address(Tmp);
  MI.getOperand(FIOperandNum)
      .ChangeToRegister(Tmp, /*isDef=*/false, /*isImp=*/false, /*isKill=*/true);
  Imm.ChangeToImmediate(0);
  return false;
}
