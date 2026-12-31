//===-- SHTargetMachine.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SHTargetMachine.h"
#include "SH.h"
#include "SHInstrInfo.h"
#include "SHMachineFunctionInfo.h"
#include "SHTargetTransformInfo.h"
#include "TargetInfo/SHTargetInfo.h"
#include "llvm/CodeGen/MachineScheduler.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/Passes.h"
#include "llvm/CodeGen/RegAllocRegistry.h"
#include "llvm/CodeGen/TargetLoweringObjectFileImpl.h"
#include "llvm/CodeGen/TargetPassConfig.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Transforms/Scalar.h"
using namespace llvm;

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void LLVMInitializeSHTarget() {
  RegisterTargetMachine<SHTargetMachine> X(getTheSHTarget());
  PassRegistry &PR = *PassRegistry::getPassRegistry();
  initializeSHAsmPrinterPass(PR);
  initializeSHDAGToDAGISelLegacyPass(PR);
  initializeSHSelectToBranchPass(PR);
  initializeSHSplitR0Pass(PR);
  initializeSHFPUPass(PR);
  initializeSHDelaySlotFillerPass(PR);
  initializeSHConstantPoolsPass(PR);
}

SHTargetMachine::SHTargetMachine(const Target &T, const Triple &TT,
                                 StringRef CPU, StringRef FS,
                                 const TargetOptions &Options,
                                 std::optional<Reloc::Model>,
                                 std::optional<CodeModel::Model> CM,
                                 CodeGenOptLevel OL, bool JIT)
    // There is no position independent code (yet).
    : CodeGenTargetMachineImpl(T, TT.computeDataLayout(), TT, CPU, FS, Options,
                               Reloc::Static,
                               getEffectiveCodeModel(CM, CodeModel::Small), OL),
      TLOF(std::make_unique<TargetLoweringObjectFileELF>()),
      Subtarget(TT, CPU, FS, *this) {
  initAsmInfo();
}

SHTargetMachine::~SHTargetMachine() = default;

TargetTransformInfo
SHTargetMachine::getTargetTransformInfo(const Function &F) const {
  return TargetTransformInfo(std::make_unique<SHTTIImpl>(this, F));
}

MachineFunctionInfo *
SHTargetMachine::createMachineFunctionInfo(BumpPtrAllocator &Allocator,
                                           const Function &F,
                                           const TargetSubtargetInfo *STI) const {
  return SHMachineFunctionInfo::create<SHMachineFunctionInfo>(Allocator, F, STI);
}

ScheduleDAGInstrs *
SHTargetMachine::createMachineScheduler(MachineSchedContext *C) const {
  // As createSchedLive, but the order of r0 has to come before the weak edges for
  // copies. Those would count as if they were in the way.
  auto *DAG =
      new ScheduleDAGMILive(C, std::make_unique<GenericScheduler>(C));
  DAG->addMutation(createSHKeepR0OrderMutation());
  DAG->addMutation(createCopyConstrainDAGMutation(DAG->TII, DAG->TRI));
  return DAG;
}

namespace {
class SHPassConfig : public TargetPassConfig {
public:
  SHPassConfig(SHTargetMachine &TM, PassManagerBase &PM)
      : TargetPassConfig(TM, PM) {
    // As late as the passes after it can do without what it does not preserve.
    insertPass(getOptLevel() == CodeGenOptLevel::None ? &PHIEliminationID
                                                      : &ProcessImplicitDefsID,
               &SHSplitR0ID);
  }

  void addIRPasses() override {
    addPass(createAtomicExpandLegacyPass());
    TargetPassConfig::addIRPasses();
    if (getOptLevel() != CodeGenOptLevel::None)
      addPass(createSHSelectToBranchPass());
  }
  bool addInstSelector() override {
    addPass(createSHISelDag(getTM<SHTargetMachine>(), getOptLevel()));
    return false;
  }
  // First what can only be in r0, for good. Anything else could take it away.
  bool addRegAssignAndRewriteOptimized() override {
    addPass(createGreedyRegisterAllocator(
        [](const TargetRegisterInfo &, const MachineRegisterInfo &MRI,
           const Register R) {
          return MRI.getRegClass(R) == &SH::GR0RegClass;
        }));
    addPass(createVirtRegRewriter(/*ClearVirtRegs=*/false));
    return TargetPassConfig::addRegAssignAndRewriteOptimized();
  }
  void addPreEmitPass() override {
    addPass(createSHFPUPass());
    addPass(createSHDelaySlotFillerPass());
    addPass(createSHConstantPoolsPass()); // last: it depends on every size
  }
};
} // namespace

TargetPassConfig *SHTargetMachine::createPassConfig(PassManagerBase &PM) {
  return new SHPassConfig(*this, PM);
}
