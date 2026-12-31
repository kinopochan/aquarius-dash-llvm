//===- SH.cpp -------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "ABIInfoImpl.h"
#include "TargetInfo.h"

using namespace clang;
using namespace clang::CodeGen;

//===----------------------------------------------------------------------===//
// SuperH ABI, the one of sh-elf-gcc -m2 -mb.
//
// Arguments are a sequence of 32-bit words: the first four in r4-r7, the others
// on the stack, and one argument may be split between the two. Aggregates are
// passed by value in the same way. Below 4 bytes they sit in the low end of
// the word, like an integer of the same size.
//
// Results are in r0 (and r1). An aggregate is only returned there if GCC gives it
// the machine mode of an integer, otherwise r2 points to a buffer. For the mode it
// needs the size and the alignment of an integer, and so does each member, except
// that a lack of alignment alone does not matter in a member.
//===----------------------------------------------------------------------===//

namespace {
class SHABIInfo : public DefaultABIInfo {
public:
  SHABIInfo(CodeGenTypes &CGT) : DefaultABIInfo(CGT) {}

  // As the integer or the words that have the same bytes.
  ABIArgInfo words(uint64_t Bytes) const {
    llvm::LLVMContext &C = getVMContext();
    if (Bytes < 4)
      return ABIArgInfo::getDirect(llvm::IntegerType::get(C, Bytes * 8));
    llvm::Type *I32 = llvm::Type::getInt32Ty(C);
    if (Bytes == 4)
      return ABIArgInfo::getDirect(I32);
    return ABIArgInfo::getDirect(llvm::ArrayType::get(I32, (Bytes + 3) / 4));
  }

  // Is there an integer of this size, ignoring the alignment of the type?
  bool hasIntegerSize(QualType Ty) const {
    ASTContext &Ctx = getContext();
    uint64_t Bytes = Ctx.getTypeSizeInChars(Ty).getQuantity();
    if (const auto *AT = Ctx.getAsArrayType(Ty)) {
      const auto *CAT = dyn_cast<ConstantArrayType>(AT);
      if (!CAT)
        return false;
      if (Bytes == 0)
        return true;
      return hasIntegerSize(AT->getElementType()) &&
             (CAT->getZExtSize() == 1 ||
              (Bytes <= 8 && llvm::isPowerOf2_64(Bytes)));
    }
    const auto *RD = Ty->getAsRecordDecl();
    if (!RD)
      return Bytes <= 8;
    if (Bytes > 8 || !llvm::isPowerOf2_64(Bytes))
      return false;
    if (const auto *CXX = dyn_cast<CXXRecordDecl>(RD))
      for (const CXXBaseSpecifier &B : CXX->bases())
        if (!B.getType()->getAsCXXRecordDecl()->isEmpty() &&
            !hasIntegerSize(B.getType()))
          return false;
    for (const FieldDecl *F : RD->fields())
      if (!F->isBitField() && !hasIntegerSize(F->getType()))
        return false;
    return true;
  }

  ABIArgInfo classifyScalar(QualType Ty) const {
    if (const auto *ED = Ty->getAsEnumDecl())
      Ty = ED->getIntegerType();
    if (const auto *EIT = Ty->getAs<BitIntType>())
      if (EIT->getNumBits() > 64)
        return getNaturalAlignIndirect(Ty, getDataLayout().getAllocaAddrSpace());
    return isPromotableIntegerTypeForABI(Ty) ? ABIArgInfo::getExtend(Ty)
                                             : ABIArgInfo::getDirect();
  }

  ABIArgInfo classifyReturn(QualType Ty) const {
    if (Ty->isVoidType())
      return ABIArgInfo::getIgnore();
    if (!isAggregateTypeForABI(Ty) && !Ty->isVectorType())
      return classifyScalar(Ty);
    uint64_t Bytes = getContext().getTypeSizeInChars(Ty).getQuantity();
    uint64_t Align = getContext().getTypeAlignInChars(Ty).getQuantity();
    if (Bytes == 0)
      return ABIArgInfo::getIgnore();
    if (llvm::isPowerOf2_64(Bytes) && Bytes <= 8 && hasIntegerSize(Ty) &&
        Align >= std::min<uint64_t>(Bytes, 4))
      return words(Bytes);
    return getNaturalAlignIndirect(Ty, getDataLayout().getAllocaAddrSpace(),
                                   /*ByVal=*/false);
  }

  ABIArgInfo classifyArgument(QualType Ty) const {
    Ty = useFirstFieldIfTransparentUnion(Ty);
    if (!isAggregateTypeForABI(Ty) && !Ty->isVectorType())
      return classifyScalar(Ty);
    // A pointer to an object of the caller's, for non-trivial C++ classes.
    if (getRecordArgABI(Ty, getCXXABI()) != CGCXXABI::RAA_Default)
      return getNaturalAlignIndirect(Ty, getDataLayout().getAllocaAddrSpace(),
                                     /*ByVal=*/false);
    uint64_t Bytes = getContext().getTypeSizeInChars(Ty).getQuantity();
    if (Bytes == 0)
      return ABIArgInfo::getIgnore();
    ABIArgInfo AI = words(Bytes);
    AI.setCanBeFlattened(true);
    return AI;
  }

  void computeInfo(CGFunctionInfo &FI) const override {
    if (!getCXXABI().classifyReturnType(FI))
      FI.getReturnInfo() = classifyReturn(FI.getReturnType());
    for (auto &I : FI.arguments())
      I.info = classifyArgument(I.type);
  }

  RValue EmitVAArg(CodeGenFunction &CGF, Address VAListAddr, QualType Ty,
                   AggValueSlot Slot) const override {
    ABIArgInfo AI = classifyArgument(Ty);
    if (AI.isIgnore())
      return Slot.asRValue();
    return emitVoidPtrVAArg(CGF, VAListAddr, Ty, AI.isIndirect(),
                            getContext().getTypeInfoInChars(Ty),
                            CharUnits::fromQuantity(4),
                            /*AllowHigherAlign=*/false, Slot,
                            /*ForceRightAdjust=*/true);
  }
};

class SHTargetCodeGenInfo : public TargetCodeGenInfo {
public:
  SHTargetCodeGenInfo(CodeGenTypes &CGT)
      : TargetCodeGenInfo(std::make_unique<SHABIInfo>(CGT)) {}

  void setTargetAttributes(const Decl *D, llvm::GlobalValue *GV,
                           CodeGen::CodeGenModule &CGM) const override {
    const auto *FD = dyn_cast_or_null<FunctionDecl>(D);
    if (GV->isDeclaration() || !FD)
      return;
    auto *F = cast<llvm::Function>(GV);
    // As gcc. There are programs which put more there, to have it survive
    // --gc-sections together with main.
    if (F->getName() == "main" && !F->hasSection() &&
        CGM.getCodeGenOpts().OptimizationLevel > 0)
      F->setSection(".text.startup");
    if (!FD->hasAttr<SHInterruptAttr>())
      return;
    F->addFnAttr("interrupt");
    F->addFnAttr(llvm::Attribute::NoInline);
  }
};
} // namespace

std::unique_ptr<TargetCodeGenInfo>
CodeGen::createSHTargetCodeGenInfo(CodeGenModule &CGM) {
  return std::make_unique<SHTargetCodeGenInfo>(CGM.getTypes());
}
