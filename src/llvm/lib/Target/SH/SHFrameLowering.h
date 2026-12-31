//===-- SHFrameLowering.h - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SH_SHFRAMELOWERING_H
#define LLVM_LIB_TARGET_SH_SHFRAMELOWERING_H

#include "SH.h"
#include "llvm/CodeGen/TargetFrameLowering.h"

namespace llvm {
class SHSubtarget;

//   incoming r15 -> +--------------------------+
//                   | r5-r7 of a variadic func.|
//                   | pushed registers         |
//                   +--------------------------+  <- r14, if realigned
//                   | local variables, spills  |
//                   | outgoing stack arguments |  (if the frame is fixed)
//        r15 ---->  +--------------------------+  <- r14 (r13 if realigned)
//
// The displacements of the SH only go upwards, so a frame pointer is of most use
// at the bottom. Only a realigned frame needs one above the gap.
class SHFrameLowering : public TargetFrameLowering {
  const SHSubtarget &STI;

  uint64_t getSavedSize(const MachineFunction &MF) const;
  void adjustSP(MachineBasicBlock &MBB, MachineBasicBlock::iterator I,
                const DebugLoc &DL, int64_t Amount, Register Scratch,
                MachineInstr::MIFlag Flag) const;

public:
  static constexpr MCPhysReg FP = SH::R14;
  static constexpr MCPhysReg BP = SH::R13;

  explicit SHFrameLowering(const SHSubtarget &STI)
      : TargetFrameLowering(StackGrowsDown, Align(4), 0, Align(4)), STI(STI) {}

  void emitPrologue(MachineFunction &MF, MachineBasicBlock &MBB) const override;
  void emitEpilogue(MachineFunction &MF, MachineBasicBlock &MBB) const override;
  MachineBasicBlock::iterator
  eliminateCallFramePseudoInstr(MachineFunction &MF, MachineBasicBlock &MBB,
                                MachineBasicBlock::iterator I) const override;
  bool hasReservedCallFrame(const MachineFunction &MF) const override;
  void determineCalleeSaves(MachineFunction &MF, BitVector &SavedRegs,
                            RegScavenger *RS = nullptr) const override;
  void processFunctionBeforeFrameFinalized(
      MachineFunction &MF, RegScavenger *RS = nullptr) const override;
  StackOffset getFrameIndexReference(const MachineFunction &MF, int FI,
                                     Register &FrameReg) const override;
  bool hasBP(const MachineFunction &MF) const;
  bool enableShrinkWrapping(const MachineFunction &MF) const override;
  bool canUseAsPrologue(const MachineBasicBlock &MBB) const override;
  bool canUseAsEpilogue(const MachineBasicBlock &MBB) const override;
  bool spillCalleeSavedRegisters(MachineBasicBlock &MBB,
                                 MachineBasicBlock::iterator MI,
                                 ArrayRef<CalleeSavedInfo> CSI,
                                 const TargetRegisterInfo *TRI) const override;
  bool
  restoreCalleeSavedRegisters(MachineBasicBlock &MBB,
                              MachineBasicBlock::iterator MI,
                              MutableArrayRef<CalleeSavedInfo> CSI,
                              const TargetRegisterInfo *TRI) const override;

  // The slot of the register scavenger has to be at the bottom.
  bool allocateScavengingFrameIndexesNearIncomingSP(
      const MachineFunction &) const override {
    return false;
  }

protected:
  bool hasFPImpl(const MachineFunction &MF) const override;
};
} // namespace llvm

#endif // LLVM_LIB_TARGET_SH_SHFRAMELOWERING_H
