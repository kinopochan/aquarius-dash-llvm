//===-- SHISelDAGToDAG.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SH.h"
#include "SHTargetMachine.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/SelectionDAGISel.h"
#include "llvm/Support/Debug.h"
#include "llvm/Support/KnownBits.h"
#include "llvm/Support/MathExtras.h"
using namespace llvm;

#define DEBUG_TYPE "sh-isel"
#define PASS_NAME "SuperH DAG->DAG Pattern Instruction Selection"

namespace {

class SHDAGToDAGISel : public SelectionDAGISel {
  const SHSubtarget *Subtarget = nullptr;

public:
  SHDAGToDAGISel() = delete;
  SHDAGToDAGISel(SHTargetMachine &TM, CodeGenOptLevel OL)
      : SelectionDAGISel(TM, OL) {}

  bool runOnMachineFunction(MachineFunction &MF) override {
    Subtarget = &MF.getSubtarget<SHSubtarget>();
    return SelectionDAGISel::runOnMachineFunction(MF);
  }

  // Always @Rn. What the instruction could take besides is not known.
  bool SelectInlineAsmMemoryOperand(const SDValue &Op,
                                    InlineAsm::ConstraintCode,
                                    std::vector<SDValue> &OutOps) override {
    OutOps.push_back(Op);
    return false;
  }

private:
#include "SHGenDAGISel.inc"

  SDValue imm(int64_t V, const SDLoc &DL) {
    return CurDAG->getSignedTargetConstant(V, DL, MVT::i32);
  }
  SDValue frameIndex(SDValue N) {
    return CurDAG->getTargetFrameIndex(cast<FrameIndexSDNode>(N)->getIndex(),
                                       MVT::i32);
  }

  bool selectAddrR(SDValue N, SDValue &Base) {
    Base = N;
    return true;
  }

  bool selectAddrRR(SDValue N, SDValue &Base, SDValue &Index) {
    if (N.getOpcode() != ISD::ADD || !N.hasOneUse() ||
        isa<ConstantSDNode>(N.getOperand(1)))
      return false;
    Base = N.getOperand(0);
    Index = N.getOperand(1);
    return true;
  }

  template <unsigned Scale>
  bool selectAddrRI(SDValue N, SDValue &Base, SDValue &Disp) {
    SDLoc DL(N);
    if (isa<FrameIndexSDNode>(N)) {
      Base = frameIndex(N);
      Disp = imm(0, DL);
      return true;
    }
    if (!CurDAG->isBaseWithConstantOffset(N))
      return false;
    int64_t C = cast<ConstantSDNode>(N.getOperand(1))->getSExtValue();
    if (isa<FrameIndexSDNode>(N.getOperand(0))) {
      Base = frameIndex(N.getOperand(0));
      Disp = imm(C, DL);
      return true;
    }
    if (C <= 0 || C > 15 * int64_t(Scale) || C % Scale)
      return false;
    Base = N.getOperand(0);
    Disp = imm(C, DL);
    return true;
  }

  SDValue emit(unsigned Opc, SDValue X, const SDLoc &DL) {
    if (Opc == SH::ADD)
      return SDValue(CurDAG->getMachineNode(Opc, DL, MVT::i32, X, X), 0);
    return SDValue(CurDAG->getMachineNode(Opc, DL, MVT::i32, X), 0);
  }

  // The instructions for a shift by a constant.
  using Steps = SmallVector<unsigned, 16>;
  static void logicalSteps(bool Left, unsigned N, Steps &S) {
    static const std::pair<unsigned, std::array<unsigned, 2>> Table[] = {
        {16, {SH::SHLR16, SH::SHLL16}},
        {8, {SH::SHLR8, SH::SHLL8}},
        {2, {SH::SHLR2, SH::SHLL2}},
        {1, {SH::SHLR, SH::ADD}}};
    for (auto &[Size, Opc] : Table)
      for (; N >= Size; N -= Size)
        S.push_back(Opc[Left]);
  }
  static void arithmeticSteps(unsigned N, Steps &S) {
    if (N >= 24) {
      S.append({SH::SHLR16, SH::SHLR8, SH::EXTSB});
      N -= 24;
    } else if (N >= 16) {
      S.append({SH::SWAPW, SH::EXTSW});
      N -= 16;
    }
    S.append(N, SH::SHAR);
  }

  SDValue selectShift(unsigned Opc, SDValue X, unsigned N, const SDLoc &DL) {
    if (N == 0)
      return X;
    // Through T.
    if (N == 31 && Opc != ISD::SHL) {
      SDNode *Sh = CurDAG->getMachineNode(SH::SHLL, DL, MVT::i32, MVT::Glue, X);
      return SDValue(CurDAG->getMachineNode(Opc == ISD::SRL ? SH::MOVT
                                                            : SH::SUBC_SAME,
                                            DL, MVT::i32, SDValue(Sh, 1)),
                     0);
    }
    Steps S;
    if (Opc == ISD::SRA)
      arithmeticSteps(N, S);
    else
      logicalSteps(Opc == ISD::SHL, N, S);
    if (Subtarget->hasShad() && S.size() > 2) {
      SDValue Amt(CurDAG->getMachineNode(
                      SH::MOVI, DL, MVT::i32,
                      imm(Opc == ISD::SHL ? int64_t(N) : -int64_t(N), DL)),
                  0);
      return SDValue(CurDAG->getMachineNode(
                         Opc == ISD::SRA ? SH::SHAD : SH::SHLD, DL, MVT::i32, X,
                         Amt),
                     0);
    }
    for (unsigned O : S)
      X = emit(O, X, DL);
    return X;
  }

  SDValue selectRotate(SDValue X, unsigned Left, const SDLoc &DL) {
    Left &= 31;
    unsigned Dist = std::min(Left, 32 - Left);
    unsigned Dist16 = Left > 16 ? Left - 16 : 16 - Left;
    if (std::min(Dist, Dist16 + 1) > 5) { // as two shifts
      SDValue A = selectShift(ISD::SHL, X, Left, DL);
      SDValue B = selectShift(ISD::SRL, X, 32 - Left, DL);
      return SDValue(CurDAG->getMachineNode(SH::OR, DL, MVT::i32, A, B), 0);
    }
    bool ByLeft = Left <= 16;
    if (Dist16 + 1 < Dist) {
      X = emit(SH::SWAPW, X, DL);
      ByLeft = Left > 16;
      Dist = Dist16;
    }
    for (; Dist; --Dist)
      X = emit(ByLeft ? SH::ROTL : SH::ROTR, X, DL);
    return X;
  }

  // Do the low 16 bits of the value tell everything about it?
  SDValue halfOperand(SDValue X, bool Signed) {
    if (Signed) {
      if (CurDAG->ComputeNumSignBits(X) < 17)
        return SDValue();
      if (X.getOpcode() == ISD::SIGN_EXTEND_INREG &&
          cast<VTSDNode>(X.getOperand(1))->getVT() == MVT::i16)
        return X.getOperand(0);
      return X;
    }
    if (!CurDAG->MaskedValueIsZero(X, APInt(32, 0xffff0000)))
      return SDValue();
    if (X.getOpcode() == ISD::AND)
      if (auto *C = dyn_cast<ConstantSDNode>(X.getOperand(1)))
        if (C->getZExtValue() == 0xffff)
          return X.getOperand(0);
    return X;
  }

  void Select(SDNode *N) override {
    if (N->isMachineOpcode()) {
      N->setNodeId(-1);
      return;
    }
    SDLoc DL(N);
    // MACL and MACH as values 0 and 1, or the other way round.
    auto FromMac = [&](SDNode *Op, unsigned First, unsigned Second) {
      SDNode *A =
          CurDAG->getMachineNode(First, DL, MVT::i32, MVT::Glue, SDValue(Op, 0));
      ReplaceUses(SDValue(N, 0), SDValue(A, 0));
      if (N->getNumValues() > 1 && !SDValue(N, 1).use_empty()) {
        SDNode *B =
            CurDAG->getMachineNode(Second, DL, MVT::i32, SDValue(A, 1));
        ReplaceUses(SDValue(N, 1), SDValue(B, 0));
      }
      CurDAG->RemoveDeadNode(N);
    };

    switch (N->getOpcode()) {
    case ISD::FrameIndex:
      ReplaceNode(N, CurDAG->getMachineNode(SH::LEA_FI, DL, MVT::i32,
                                            frameIndex(SDValue(N, 0)),
                                            imm(0, DL)));
      return;
    case ISD::ADD:
    case ISD::OR:
      if (isa<FrameIndexSDNode>(N->getOperand(0)) &&
          CurDAG->isBaseWithConstantOffset(SDValue(N, 0))) {
        ReplaceNode(N, CurDAG->getMachineNode(
                           SH::LEA_FI, DL, MVT::i32,
                           frameIndex(N->getOperand(0)),
                           imm(cast<ConstantSDNode>(N->getOperand(1))
                                   ->getSExtValue(),
                               DL)));
        return;
      }
      break;
    case ISD::MUL: {
      SDValue A = N->getOperand(0), B = N->getOperand(1);
      unsigned Opc = SH::MULL;
      for (bool Signed : {true, false}) {
        SDValue HA = halfOperand(A, Signed), HB = halfOperand(B, Signed);
        if (HA && HB) {
          A = HA;
          B = HB;
          Opc = Signed ? SH::MULSW : SH::MULUW;
          break;
        }
      }
      FromMac(CurDAG->getMachineNode(Opc, DL, MVT::Glue, A, B), SH::ST_MACL, 0);
      return;
    }
    case ISD::UMUL_LOHI:
    case ISD::SMUL_LOHI:
      FromMac(CurDAG->getMachineNode(N->getOpcode() == ISD::UMUL_LOHI
                                         ? SH::DMULU
                                         : SH::DMULS,
                                     DL, MVT::Glue, N->getOperand(0),
                                     N->getOperand(1)),
              SH::ST_MACL, SH::ST_MACH);
      return;
    case ISD::UDIVREM:
    case ISD::SDIVREM:
      FromMac(CurDAG->getMachineNode(
                  N->getOpcode() == ISD::UDIVREM ? SH::DIVU : SH::DIVS, DL,
                  MVT::Glue, N->getOperand(0), N->getOperand(1)),
              SH::ST_MACH, SH::ST_MACL);
      return;
    case ISD::SHL:
    case ISD::SRL:
    case ISD::SRA:
      if (auto *C = dyn_cast<ConstantSDNode>(N->getOperand(1))) {
        SDValue R = selectShift(N->getOpcode(), N->getOperand(0),
                                C->getZExtValue() & 31, DL);
        ReplaceUses(SDValue(N, 0), R);
        CurDAG->RemoveDeadNode(N);
        return;
      }
      break;
    case ISD::ROTL:
    case ISD::ROTR:
      if (auto *C = dyn_cast<ConstantSDNode>(N->getOperand(1))) {
        unsigned Amt = C->getZExtValue();
        unsigned Left = (N->getOpcode() == ISD::ROTL ? Amt : 0 - Amt) & 31;
        unsigned Dist = std::min(Left, 32 - Left);
        unsigned Dist16 = Left > 16 ? Left - 16 : 16 - Left;
        if (Subtarget->hasRotv() && std::min(Dist, Dist16 + 1) > 2)
          break;
        ReplaceUses(SDValue(N, 0), selectRotate(N->getOperand(0), Left, DL));
        CurDAG->RemoveDeadNode(N);
        return;
      }
      break;
    case SHISD::TST: {
      // x = y - 1; T = x == 0
      SDValue X = N->getOperand(0);
      if (X != N->getOperand(1) || X.getOpcode() != ISD::ADD ||
          !isAllOnesConstant(X.getOperand(1)))
        break;
      SDNode *DT = CurDAG->getMachineNode(SH::DT, DL, MVT::i32, MVT::i32,
                                          X.getOperand(0));
      ReplaceUses(X, SDValue(DT, 0));
      ReplaceUses(SDValue(N, 0), SDValue(DT, 1));
      CurDAG->RemoveDeadNode(N);
      return;
    }
    case ISD::LOAD: {
      auto *LD = cast<LoadSDNode>(N);
      if (LD->getAddressingMode() != ISD::POST_INC)
        break;
      unsigned Opc = LD->getMemoryVT() == MVT::i8    ? SH::MOVB_Linc
                     : LD->getMemoryVT() == MVT::i16 ? SH::MOVW_Linc
                                                     : SH::MOVL_Linc;
      SDNode *R = CurDAG->getMachineNode(Opc, DL, MVT::i32, MVT::i32,
                                         MVT::Other, LD->getBasePtr(),
                                         LD->getChain());
      CurDAG->setNodeMemRefs(cast<MachineSDNode>(R), {LD->getMemOperand()});
      ReplaceNode(N, R);
      return;
    }
    case ISD::STORE: {
      auto *ST = cast<StoreSDNode>(N);
      if (ST->getAddressingMode() != ISD::PRE_DEC)
        break;
      unsigned Opc = ST->getMemoryVT() == MVT::i8    ? SH::MOVB_Sdec
                     : ST->getMemoryVT() == MVT::i16 ? SH::MOVW_Sdec
                                                     : SH::MOVL_Sdec;
      SDNode *R =
          CurDAG->getMachineNode(Opc, DL, MVT::i32, MVT::Other, ST->getValue(),
                                 ST->getBasePtr(), ST->getChain());
      CurDAG->setNodeMemRefs(cast<MachineSDNode>(R), {ST->getMemOperand()});
      ReplaceNode(N, R);
      return;
    }
    default:
      break;
    }
    SelectCode(N);
  }
};

class SHDAGToDAGISelLegacy : public SelectionDAGISelLegacy {
public:
  static char ID;
  SHDAGToDAGISelLegacy(SHTargetMachine &TM, CodeGenOptLevel OL)
      : SelectionDAGISelLegacy(ID, std::make_unique<SHDAGToDAGISel>(TM, OL)) {}
};

} // namespace

char SHDAGToDAGISelLegacy::ID = 0;

INITIALIZE_PASS(SHDAGToDAGISelLegacy, DEBUG_TYPE, PASS_NAME, false, false)

FunctionPass *llvm::createSHISelDag(SHTargetMachine &TM, CodeGenOptLevel OL) {
  return new SHDAGToDAGISelLegacy(TM, OL);
}
