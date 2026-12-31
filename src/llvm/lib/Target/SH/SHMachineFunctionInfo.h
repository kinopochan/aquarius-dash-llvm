//===-- SHMachineFunctionInfo.h - SuperH -----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SH_SHMACHINEFUNCTIONINFO_H
#define LLVM_LIB_TARGET_SH_SHMACHINEFUNCTIONINFO_H

#include "llvm/CodeGen/MachineFunction.h"

namespace llvm {
class SHMachineFunctionInfo : public MachineFunctionInfo {
  int VarArgsFrameIndex = 0;
  unsigned VarArgsSaveSize = 0; // bytes, right below the incoming stack
  Register SRetReg;             // holds the address of the result

public:
  SHMachineFunctionInfo(const Function &F, const TargetSubtargetInfo *STI) {
  }
  MachineFunctionInfo *
  clone(BumpPtrAllocator &Allocator, MachineFunction &DestMF,
        const DenseMap<MachineBasicBlock *, MachineBasicBlock *> &Src2DstMBB)
      const override {
    return DestMF.cloneInfo<SHMachineFunctionInfo>(*this);
  }
  int getVarArgsFrameIndex() const { return VarArgsFrameIndex; }
  void setVarArgsFrameIndex(int I) { VarArgsFrameIndex = I; }
  unsigned getVarArgsSaveSize() const { return VarArgsSaveSize; }
  void setVarArgsSaveSize(unsigned N) { VarArgsSaveSize = N; }
  Register getSRetReg() const { return SRetReg; }
  void setSRetReg(Register R) { SRetReg = R; }
};
} // namespace llvm

#endif // LLVM_LIB_TARGET_SH_SHMACHINEFUNCTIONINFO_H
