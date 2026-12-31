//===-- SHSelectToBranch.cpp - Turn "x + (c ? v : 0)" into branches -------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The passes before this one turn
//     if (c) { x += v; y += w; }
// into
//     x += c ? v : 0;  y += c ? w : 0;
// which is good for a CPU with conditional moves. Here a select is a branch
// around a move, so that is the branch of the original with more work added.
// This pass goes back to the original.
//
//===----------------------------------------------------------------------===//

#include "SH.h"
#include "llvm/ADT/MapVector.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/Analysis/ValueTracking.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/InstrTypes.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/MDBuilder.h"
#include "llvm/InitializePasses.h"
#include "llvm/Pass.h"
#include "llvm/Transforms/Utils/BasicBlockUtils.h"
using namespace llvm;

#define DEBUG_TYPE "sh-select-to-branch"

namespace {
// Op does nothing if the condition is OnTrue's opposite.
struct Candidate {
  SelectInst *Sel;
  BinaryOperator *Op;
  bool OnTrue;
  Value *kept() const { // what Op is when it does nothing
    return Op->getOperand(Op->getOperand(0) == Sel ? 1 : 0);
  }
  Value *arm() const {
    return OnTrue ? Sel->getTrueValue() : Sel->getFalseValue();
  }
};

class SHSelectToBranch : public FunctionPass {
public:
  static char ID;
  SHSelectToBranch() : FunctionPass(ID) {}
  StringRef getPassName() const override { return "SH select to branch"; }
  bool runOnFunction(Function &F) override;

private:
  bool runOnBlock(BasicBlock &BB);
};
} // namespace

char SHSelectToBranch::ID = 0;
INITIALIZE_PASS(SHSelectToBranch, DEBUG_TYPE, "SH select to branch", false,
                false)
FunctionPass *llvm::createSHSelectToBranchPass() {
  return new SHSelectToBranch();
}

static bool match(SelectInst *Sel, Candidate &C) {
  if (!Sel->hasOneUse() || !Sel->getCondition()->getType()->isIntegerTy(1))
    return false;
  auto *Op = dyn_cast<BinaryOperator>(Sel->user_back());
  if (!Op || Op->getParent() != Sel->getParent() ||
      Op->getOperand(0) == Op->getOperand(1))
    return false;
  bool IsRHS = Op->getOperand(1) == Sel;
  bool NSZ = isa<FPMathOperator>(Op) && Op->hasNoSignedZeros();
  Constant *Id = ConstantExpr::getBinOpIdentity(Op->getOpcode(), Op->getType(),
                                                /*AllowRHSConstant=*/IsRHS, NSZ);
  if (!Id)
    return false;
  if (Sel->getFalseValue() == Id)
    C = {Sel, Op, true};
  else if (Sel->getTrueValue() == Id)
    C = {Sel, Op, false};
  else
    return false;
  return true;
}

// Is V there at P?
static bool isBefore(const Value *V, const Instruction *P) {
  auto *I = dyn_cast<Instruction>(V);
  return !I || I->getParent() != P->getParent() || I->comesBefore(P);
}

// What only Op needs can move along with it.
static void sinkOperands(Instruction *Op, BasicBlock *From) {
  for (Value *V : Op->operands()) {
    auto *I = dyn_cast<Instruction>(V);
    if (!I || I->getParent() != From || !I->hasOneUse() || isa<PHINode>(I) ||
        isa<AllocaInst>(I) || I->isEHPad() || I->mayReadOrWriteMemory() ||
        I->mayHaveSideEffects() || isa<CallBase>(I))
      continue;
    I->moveBefore(Op->getIterator());
    sinkOperands(I, From);
  }
}

bool SHSelectToBranch::runOnBlock(BasicBlock &BB) {
  MapVector<Value *, SmallVector<Candidate, 4>> Groups;
  DenseMap<Value *, unsigned> NumSelects;
  for (Instruction &I : BB)
    if (auto *Sel = dyn_cast<SelectInst>(&I)) {
      ++NumSelects[Sel->getCondition()];
      Candidate C;
      if (match(Sel, C))
        Groups[Sel->getCondition()].push_back(C);
    }

  for (auto &[Cond, All] : Groups) {
    // The selects that stay would need a branch of their own.
    if (NumSelects[Cond] != All.size())
      continue;
    // Everything goes to where the first one is.
    llvm::sort(All, [](const Candidate &A, const Candidate &B) {
      return A.Op->comesBefore(B.Op);
    });
    Instruction *P = All.front().Op;
    if (!all_of(All, [&](const Candidate &C) {
          return isBefore(C.kept(), P) && isBefore(C.arm(), P);
        }))
      continue;

    bool AnyTrue = any_of(All, [](const Candidate &C) { return C.OnTrue; });
    bool AnyFalse = any_of(All, [](const Candidate &C) { return !C.OnTrue; });
    IRBuilder<> B(P);
    Value *Br = Cond;
    if (!isGuaranteedNotToBeUndefOrPoison(Cond, nullptr, P))
      Br = B.CreateFreeze(Cond, Cond->getName() + ".fr");
    Instruction *Then = nullptr, *Else = nullptr;
    if (AnyTrue && AnyFalse)
      SplitBlockAndInsertIfThenElse(Br, P->getIterator(), &Then, &Else);
    else if (AnyTrue)
      Then = SplitBlockAndInsertIfThen(Br, P->getIterator(), false);
    else
      Else = SplitBlockAndInsertIfElse(Br, P->getIterator(), false);

    BasicBlock *Tail = P->getParent();
    for (const Candidate &C : All) {
      Instruction *Term = C.OnTrue ? Then : Else;
      BasicBlock *With = Term->getParent();
      PHINode *Phi =
          PHINode::Create(C.Op->getType(), 2, "", Tail->begin());
      Phi->setDebugLoc(C.Op->getDebugLoc());
      Phi->takeName(C.Op);
      C.Op->replaceAllUsesWith(Phi);
      Value *Kept = C.kept(), *Arm = C.arm();
      C.Op->moveBefore(Term->getIterator());
      C.Op->replaceUsesOfWith(C.Sel, Arm);
      C.Sel->eraseFromParent();
      for (BasicBlock *Pred : predecessors(Tail))
        Phi->addIncoming(Pred == With ? C.Op : Kept, Pred);
    }
    for (const Candidate &C : All)
      sinkOperands(C.Op, &BB);
    return true; // the rest of the block is another block now
  }
  return false;
}

bool SHSelectToBranch::runOnFunction(Function &F) {
  if (skipFunction(F))
    return false;
  bool Changed = false;
  for (auto It = F.begin(); It != F.end();) {
    // What was split off comes later, but may not be right after this block.
    if (runOnBlock(*It))
      Changed = true; // look again at what is left
    else
      ++It;
  }
  return Changed;
}
