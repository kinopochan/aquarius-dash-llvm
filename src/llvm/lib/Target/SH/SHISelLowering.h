//===-- SHISelLowering.h - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SH_SHISELLOWERING_H
#define LLVM_LIB_TARGET_SH_SHISELLOWERING_H

#include "MCTargetDesc/SHMCTargetDesc.h"
#include "SHSelectionDAGInfo.h"
#include "llvm/CodeGen/TargetLowering.h"

namespace llvm {
class SHSubtarget;

class SHTargetLowering : public TargetLowering {
  const SHSubtarget &STI;

public:
  SHTargetLowering(const TargetMachine &TM, const SHSubtarget &STI);

  SDValue LowerOperation(SDValue Op, SelectionDAG &DAG) const override;
  void ReplaceNodeResults(SDNode *N, SmallVectorImpl<SDValue> &Results,
                          SelectionDAG &DAG) const override;
  SDValue PerformDAGCombine(SDNode *N, DAGCombinerInfo &DCI) const override;
  void computeKnownBitsForTargetNode(const SDValue Op, KnownBits &Known,
                                     const APInt &DemandedElts,
                                     const SelectionDAG &DAG,
                                     unsigned Depth) const override;
  unsigned ComputeNumSignBitsForTargetNode(SDValue Op, const APInt &,
                                           const SelectionDAG &DAG,
                                           unsigned Depth) const override;
  MachineBasicBlock *
  EmitInstrWithCustomInserter(MachineInstr &MI,
                              MachineBasicBlock *MBB) const override;
  void finalizeLowering(MachineFunction &MF) const override;

  EVT getSetCCResultType(const DataLayout &, LLVMContext &,
                         EVT VT) const override {
    return VT.isVector() ? VT.changeVectorElementTypeToInteger() : MVT::i32;
  }
  MVT getScalarShiftAmountTy(const DataLayout &, EVT) const override {
    return MVT::i32;
  }
  bool isLegalAddressingMode(const DataLayout &DL, const AddrMode &AM, Type *Ty,
                             unsigned AS,
                             Instruction *I = nullptr) const override;
  bool getPreIndexedAddressParts(SDNode *N, SDValue &Base, SDValue &Offset,
                                 ISD::MemIndexedMode &AM,
                                 SelectionDAG &DAG) const override;
  bool getPostIndexedAddressParts(SDNode *N, SDNode *Op, SDValue &Base,
                                  SDValue &Offset, ISD::MemIndexedMode &AM,
                                  SelectionDAG &DAG) const override;
  bool isLegalAddImmediate(int64_t Imm) const override {
    return isInt<8>(Imm);
  }
  bool isLegalICmpImmediate(int64_t Imm) const override {
    return isInt<8>(Imm);
  }
  bool isTruncateFree(Type *From, Type *To) const override {
    return From->isIntegerTy() && To->isIntegerTy() &&
           From->getPrimitiveSizeInBits() > To->getPrimitiveSizeInBits();
  }
  bool isTruncateFree(EVT From, EVT To) const override {
    return From.isScalarInteger() && To.isScalarInteger() &&
           From.getSizeInBits() > To.getSizeInBits();
  }
  bool shouldConvertConstantLoadToIntImm(const APInt &, Type *) const override {
    return true;
  }
  // Three operands go to the FPU at once, for a*b+c (and only that) in C.
  bool isFMAFasterThanFMulAndFAdd(const MachineFunction &,
                                  EVT VT) const override;
  bool decomposeMulByConstant(LLVMContext &, EVT VT, SDValue C) const override;
  // A displacement is better than an address per access.
  bool isOffsetFoldingLegal(const GlobalAddressSDNode *) const override {
    return false;
  }

  AtomicExpansionKind
  shouldExpandAtomicRMWInIR(const AtomicRMWInst *RMW) const override;

  Register getExceptionPointerRegister(const Constant *) const override {
    return SH::R4;
  }
  Register getExceptionSelectorRegister(const Constant *) const override {
    return SH::R5;
  }

  ConstraintType getConstraintType(StringRef Constraint) const override;
  std::pair<unsigned, const TargetRegisterClass *>
  getRegForInlineAsmConstraint(const TargetRegisterInfo *TRI,
                               StringRef Constraint, MVT VT) const override;
  void LowerAsmOperandForConstraint(SDValue Op, StringRef Constraint,
                                    std::vector<SDValue> &Ops,
                                    SelectionDAG &DAG) const override;
  Register getRegisterByName(const char *RegName, LLT VT,
                             const MachineFunction &MF) const override;

  bool mayBeEmittedAsTailCall(const CallInst *CI) const override;
  bool CanLowerReturn(CallingConv::ID CallConv, MachineFunction &MF,
                      bool IsVarArg,
                      const SmallVectorImpl<ISD::OutputArg> &Outs,
                      LLVMContext &Context, const Type *RetTy) const override;

private:
  // The T bit for a comparison. Sets Inv if it is the opposite.
  SDValue getT(SDValue LHS, SDValue RHS, ISD::CondCode CC, bool &Inv,
               const SDLoc &DL, SelectionDAG &DAG) const;
  SDValue combineFloat(SDNode *N, SelectionDAG &DAG) const;
  SDValue lowerCarryOp(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerSelectCC(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerShift(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerRotate(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerRem(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerCmpSwap(SDValue Op, SelectionDAG &DAG) const;

  SDValue LowerFormalArguments(SDValue Chain, CallingConv::ID CallConv,
                               bool IsVarArg,
                               const SmallVectorImpl<ISD::InputArg> &Ins,
                               const SDLoc &DL, SelectionDAG &DAG,
                               SmallVectorImpl<SDValue> &InVals) const override;
  SDValue LowerCall(TargetLowering::CallLoweringInfo &CLI,
                    SmallVectorImpl<SDValue> &InVals) const override;
  SDValue LowerReturn(SDValue Chain, CallingConv::ID CallConv, bool IsVarArg,
                      const SmallVectorImpl<ISD::OutputArg> &Outs,
                      const SmallVectorImpl<SDValue> &OutVals, const SDLoc &DL,
                      SelectionDAG &DAG) const override;
};
} // namespace llvm

#endif // LLVM_LIB_TARGET_SH_SHISELLOWERING_H
