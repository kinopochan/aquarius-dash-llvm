//===-- SHInstrInfo.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SHInstrInfo.h"
#include "SH.h"
#include "SHSubtarget.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineMemOperand.h"
#include "llvm/Support/ErrorHandling.h"

#define GET_INSTRINFO_CTOR_DTOR
#include "SHGenInstrInfo.inc"

using namespace llvm;

SHInstrInfo::SHInstrInfo(const SHSubtarget &STI)
    : SHGenInstrInfo(STI, RegisterInfo, SH::ADJCALLSTACKDOWN,
                     SH::ADJCALLSTACKUP),
      RegisterInfo() {}

static Register stackSlot(const MachineInstr &MI, unsigned Opc, int &FI) {
  if (MI.getOpcode() != Opc || !MI.getOperand(1).isFI() ||
      !MI.getOperand(2).isImm() || MI.getOperand(2).getImm() != 0)
    return Register();
  FI = MI.getOperand(1).getIndex();
  return MI.getOperand(0).getReg();
}
Register SHInstrInfo::isLoadFromStackSlot(const MachineInstr &MI,
                                          int &FrameIndex) const {
  return stackSlot(MI, SH::MOVL_Lri, FrameIndex);
}
Register SHInstrInfo::isStoreToStackSlot(const MachineInstr &MI,
                                         int &FrameIndex) const {
  return stackSlot(MI, SH::MOVL_Sri, FrameIndex);
}

void SHInstrInfo::copyPhysReg(MachineBasicBlock &MBB,
                              MachineBasicBlock::iterator I, const DebugLoc &DL,
                              Register Dst, Register Src, bool KillSrc, bool,
                              bool) const {
  auto IsGPR = [](Register R) { return SH::GPRRegClass.contains(R); };
  if (IsGPR(Dst) && IsGPR(Src)) {
    BuildMI(MBB, I, DL, get(SH::MOV), Dst).addReg(Src, getKillRegState(KillSrc));
    return;
  }
  if (IsGPR(Dst)) {
    unsigned Opc = 0;
    switch (Src.id()) {
    case SH::T:
      Opc = SH::MOVT;
      break;
    case SH::MACH:
      Opc = SH::ST_MACH;
      break;
    case SH::MACL:
      Opc = SH::ST_MACL;
      break;
    case SH::PR:
      Opc = SH::ST_PR;
      break;
    case SH::GBR:
      Opc = SH::ST_GBR;
      break;
    case SH::VBR:
      Opc = SH::ST_VBR;
      break;
    case SH::SR:
      Opc = SH::ST_SR;
      break;
    default:
      llvm_unreachable("impossible register copy");
    }
    BuildMI(MBB, I, DL, get(Opc), Dst);
    return;
  }
  unsigned Opc = 0;
  switch (Dst.id()) {
  case SH::T: // the register holds 0 or 1
    Opc = SH::CMPPL;
    break;
  case SH::MACH:
    Opc = SH::LD_MACH;
    break;
  case SH::MACL:
    Opc = SH::LD_MACL;
    break;
  case SH::PR:
    Opc = SH::LD_PR;
    break;
  case SH::GBR:
    Opc = SH::LD_GBR;
    break;
  case SH::VBR:
    Opc = SH::LD_VBR;
    break;
  case SH::SR:
    Opc = SH::LD_SR;
    break;
  default:
    llvm_unreachable("impossible register copy");
  }
  BuildMI(MBB, I, DL, get(Opc)).addReg(Src, getKillRegState(KillSrc));
}

std::optional<DestSourcePair>
SHInstrInfo::isCopyInstrImpl(const MachineInstr &MI) const {
  if (MI.getOpcode() == SH::MOV)
    return DestSourcePair{MI.getOperand(0), MI.getOperand(1)};
  return std::nullopt;
}

static MachineMemOperand *slotMMO(MachineFunction &MF, int FI,
                                  MachineMemOperand::Flags F) {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  return MF.getMachineMemOperand(MachinePointerInfo::getFixedStack(MF, FI), F,
                                 MFI.getObjectSize(FI), MFI.getObjectAlign(FI));
}

void SHInstrInfo::storeRegToStackSlot(MachineBasicBlock &MBB,
                                      MachineBasicBlock::iterator I,
                                      Register SrcReg, bool IsKill, int FI,
                                      const TargetRegisterClass *, Register,
                                      MachineInstr::MIFlag Flags) const {
  DebugLoc DL = I != MBB.end() ? I->getDebugLoc() : DebugLoc();
  BuildMI(MBB, I, DL, get(SH::MOVL_Sri))
      .addReg(SrcReg, getKillRegState(IsKill))
      .addFrameIndex(FI)
      .addImm(0)
      .addMemOperand(slotMMO(*MBB.getParent(), FI, MachineMemOperand::MOStore))
      .setMIFlag(Flags);
}

void SHInstrInfo::loadRegFromStackSlot(MachineBasicBlock &MBB,
                                       MachineBasicBlock::iterator I,
                                       Register DestReg, int FI,
                                       const TargetRegisterClass *, Register,
                                       unsigned,
                                       MachineInstr::MIFlag Flags) const {
  DebugLoc DL = I != MBB.end() ? I->getDebugLoc() : DebugLoc();
  BuildMI(MBB, I, DL, get(SH::MOVL_Lri), DestReg)
      .addFrameIndex(FI)
      .addImm(0)
      .addMemOperand(slotMMO(*MBB.getParent(), FI, MachineMemOperand::MOLoad))
      .setMIFlag(Flags);
}

bool SHInstrInfo::expandPostRAPseudo(MachineInstr &MI) const {
  MachineBasicBlock &MBB = *MI.getParent();
  DebugLoc DL = MI.getDebugLoc();
  switch (MI.getOpcode()) {
  default:
    return false;
  case SH::SUBC_SAME: {
    Register R = MI.getOperand(0).getReg();
    BuildMI(MBB, MI, DL, get(SH::SUBC), R)
        .addReg(R, RegState::Undef)
        .addReg(R, RegState::Undef);
    break;
  }
  case SH::MOVi32: {
    // Constants that take two short instructions. SHConstantPools puts the
    // others in memory.
    if (!MI.getOperand(1).isImm())
      return false;
    Register R = MI.getOperand(0).getReg();
    int64_t V = SignExtend64<32>(MI.getOperand(1).getImm());
    unsigned Second = 0;
    int64_t First = V;
    auto Shifted = [&](unsigned N, unsigned Opc) {
      if (!Second && !isInt<8>(V) && isInt<8>(V >> N) && ((V >> N) << N) == V) {
        First = V >> N;
        Second = Opc;
      }
    };
    if (!isInt<8>(V)) {
      if (isUInt<8>(V)) {
        First = SignExtend64<8>(V);
        Second = SH::EXTUB;
      } else if (isUInt<16>(V) && isInt<8>(SignExtend64<16>(V))) {
        First = SignExtend64<16>(V);
        Second = SH::EXTUW;
      }
      Shifted(1, SH::ADD);
      Shifted(2, SH::SHLL2);
      Shifted(8, SH::SHLL8);
      Shifted(16, SH::SHLL16);
      if (!Second)
        return false;
      // If it is needed again, mov.w and a place in the pool is shorter.
      if (isInt<16>(V) && MBB.getParent()->getFunction().hasOptSize())
        for (const MachineBasicBlock &B : *MBB.getParent())
          for (const MachineInstr &Other : B)
            if (&Other != &MI && Other.getOpcode() == SH::MOVi32 &&
                Other.getOperand(1).isImm() &&
                SignExtend64<32>(Other.getOperand(1).getImm()) == V)
              return false;
    }
    BuildMI(MBB, MI, DL, get(SH::MOVI), R).addImm(First);
    if (Second) {
      auto MIB = BuildMI(MBB, MI, DL, get(Second), R).addReg(R);
      if (Second == SH::ADD)
        MIB.addReg(R);
    }
    break;
  }
  }
  MI.eraseFromParent();
  return true;
}

unsigned SHInstrInfo::getInstSizeInBytes(const MachineInstr &MI) const {
  if (MI.isInlineAsm()) {
    const MachineFunction *MF = MI.getParent()->getParent();
    return getInlineAsmLength(MI.getOperand(0).getSymbolName(),
                              MF->getTarget().getMCAsmInfo());
  }
  if (MI.isMetaInstruction())
    return 0;
  return MI.getDesc().getSize();
}

static bool isBranchOpc(unsigned Opc) {
  return Opc == SH::BT || Opc == SH::BF || Opc == SH::BRA;
}

MachineBasicBlock *
SHInstrInfo::getBranchDestBlock(const MachineInstr &MI) const {
  return MI.getOperand(0).getMBB();
}

bool SHInstrInfo::analyzeBranch(MachineBasicBlock &MBB, MachineBasicBlock *&TBB,
                                MachineBasicBlock *&FBB,
                                SmallVectorImpl<MachineOperand> &Cond,
                                bool AllowModify) const {
  TBB = FBB = nullptr;
  Cond.clear();
  MachineBasicBlock::iterator I = MBB.end();
  while (I != MBB.begin()) {
    --I;
    if (I->isDebugInstr())
      continue;
    if (!isUnpredicatedTerminator(*I))
      break;
    if (!isBranchOpc(I->getOpcode()))
      return true;
    if (I->getOpcode() == SH::BRA) {
      if (AllowModify)
        while (std::next(I) != MBB.end())
          std::next(I)->eraseFromParent();
      TBB = I->getOperand(0).getMBB();
      FBB = nullptr;
      Cond.clear();
      continue;
    }
    if (!Cond.empty())
      return true;
    FBB = TBB;
    TBB = I->getOperand(0).getMBB();
    Cond.push_back(MachineOperand::CreateImm(I->getOpcode()));
  }
  return false;
}

unsigned SHInstrInfo::removeBranch(MachineBasicBlock &MBB,
                                   int *BytesRemoved) const {
  unsigned Count = 0;
  int Bytes = 0;
  for (;;) {
    MachineBasicBlock::iterator I = MBB.getLastNonDebugInstr();
    if (I == MBB.end() || !isBranchOpc(I->getOpcode()))
      break;
    Bytes += getInstSizeInBytes(*I);
    I->eraseFromParent();
    ++Count;
  }
  if (BytesRemoved)
    *BytesRemoved = Bytes;
  return Count;
}

unsigned SHInstrInfo::insertBranch(MachineBasicBlock &MBB,
                                   MachineBasicBlock *TBB,
                                   MachineBasicBlock *FBB,
                                   ArrayRef<MachineOperand> Cond,
                                   const DebugLoc &DL, int *BytesAdded) const {
  assert(TBB && "insertBranch must not be told to insert a fallthrough");
  unsigned Count = 0;
  if (!Cond.empty()) {
    BuildMI(&MBB, DL, get(Cond[0].getImm())).addMBB(TBB);
    ++Count;
    TBB = FBB;
  }
  if (TBB) {
    BuildMI(&MBB, DL, get(SH::BRA)).addMBB(TBB);
    ++Count;
  }
  if (BytesAdded)
    *BytesAdded = Count * 2;
  return Count;
}

bool SHInstrInfo::reverseBranchCondition(
    SmallVectorImpl<MachineOperand> &Cond) const {
  Cond[0].setImm(Cond[0].getImm() == SH::BT ? SH::BF : SH::BT);
  return false;
}
