//===-- SH.h - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SH_SH_H
#define LLVM_LIB_TARGET_SH_SH_H

#include "MCTargetDesc/SHMCTargetDesc.h"
#include "llvm/Target/TargetMachine.h"

namespace llvm {
class FunctionPass;
class PassRegistry;
class ScheduleDAGMutation;
class SHTargetMachine;

FunctionPass *createSHSelectToBranchPass();
FunctionPass *createSHISelDag(SHTargetMachine &TM, CodeGenOptLevel OptLevel);
extern char &SHSplitR0ID;
std::unique_ptr<ScheduleDAGMutation> createSHKeepR0OrderMutation();
FunctionPass *createSHFPUPass();
FunctionPass *createSHDelaySlotFillerPass();
FunctionPass *createSHConstantPoolsPass();

void initializeSHAsmPrinterPass(PassRegistry &);
void initializeSHDAGToDAGISelLegacyPass(PassRegistry &);
void initializeSHSelectToBranchPass(PassRegistry &);
void initializeSHSplitR0Pass(PassRegistry &);
void initializeSHFPUPass(PassRegistry &);
void initializeSHDelaySlotFillerPass(PassRegistry &);
void initializeSHConstantPoolsPass(PassRegistry &);
} // namespace llvm

#endif // LLVM_LIB_TARGET_SH_SH_H
