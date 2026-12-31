//===-- SHTargetTransformInfo.h - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SH_SHTARGETTRANSFORMINFO_H
#define LLVM_LIB_TARGET_SH_SHTARGETTRANSFORMINFO_H

#include "SHTargetMachine.h"
#include "llvm/CodeGen/BasicTTIImpl.h"

namespace llvm {
class SHTTIImpl final : public BasicTTIImplBase<SHTTIImpl> {
  typedef BasicTTIImplBase<SHTTIImpl> BaseT;
  typedef TargetTransformInfo TTI;
  friend BaseT;

  const SHSubtarget *ST;
  const SHTargetLowering *TLI;
  const SHSubtarget *getST() const { return ST; }
  const SHTargetLowering *getTLI() const { return TLI; }

public:
  explicit SHTTIImpl(const SHTargetMachine *TM, const Function &F)
      : BaseT(TM, F.getDataLayout()), ST(TM->getSubtargetImpl(F)),
        TLI(ST->getTargetLowering()) {}

  unsigned getNumberOfRegisters(unsigned ClassID) const override {
    return ClassID == 0 ? 14 : 0; // no vectors
  }

  // mov #imm8, or a load from a constant pool.
  InstructionCost getIntImmCost(const APInt &Imm, Type *Ty,
                                TTI::TargetCostKind) const override {
    if (Imm.getBitWidth() > 64)
      return TTI::TCC_Expensive;
    return isInt<8>(Imm.getSExtValue()) ? TTI::TCC_Basic : 2 * TTI::TCC_Basic;
  }
  InstructionCost
  getIntImmCostInst(unsigned Opcode, unsigned Idx, const APInt &Imm, Type *Ty,
                    TTI::TargetCostKind CostKind,
                    Instruction *Inst = nullptr) const override {
    if (Imm.getBitWidth() > 64)
      return TTI::TCC_Free;
    int64_t V = Imm.getSExtValue();
    switch (Opcode) {
    case Instruction::Add:
    case Instruction::Sub:
      if (V >= -254 && V <= 254)
        return TTI::TCC_Free;
      break;
    case Instruction::And:
      if (V == 0xffff)
        return TTI::TCC_Free;
      [[fallthrough]];
    case Instruction::Or:
    case Instruction::Xor:
      if (isUInt<8>(V))
        return TTI::TCC_Free;
      break;
    case Instruction::Store:
      if (Idx != 0)
        return TTI::TCC_Free;
      break;
    case Instruction::ICmp:
      if (Idx == 1 && isInt<8>(V))
        return TTI::TCC_Free;
      break;
    case Instruction::Mul:
    case Instruction::PHI:
    case Instruction::Call:
    case Instruction::Select:
    case Instruction::Ret:
      break;
    default: // shifts, divisions (which look at the constant), GEPs, ...
      return TTI::TCC_Free;
    }
    return getIntImmCost(Imm, Ty, CostKind);
  }

  // mov @Rm+,Rn and mov Rm,@-Rn
  bool isIndexedLoadLegal(TTI::MemIndexedMode M, Type *Ty) const override {
    return M == TTI::MIM_PostInc && fits(Ty);
  }
  bool isIndexedStoreLegal(TTI::MemIndexedMode M, Type *Ty) const override {
    return M == TTI::MIM_PreDec && fits(Ty);
  }

private:
  static bool fits(Type *Ty) {
    return Ty->isPointerTy() || Ty->isIntegerTy(8) || Ty->isIntegerTy(16) ||
           Ty->isIntegerTy(32) || Ty->isFloatTy();
  }
};
} // namespace llvm

#endif // LLVM_LIB_TARGET_SH_SHTARGETTRANSFORMINFO_H
