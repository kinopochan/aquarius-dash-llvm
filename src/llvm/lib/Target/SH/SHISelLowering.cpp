//===-- SHISelLowering.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SHISelLowering.h"
#include "SH.h"
#include "SHMachineFunctionInfo.h"
#include "SHSubtarget.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/CodeGen/CallingConvLower.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/SelectionDAG.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/DiagnosticInfo.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/Instructions.h"
#include "llvm/Support/KnownBits.h"
using namespace llvm;

#define DEBUG_TYPE "sh-lower"

#include "SHGenCallingConv.inc"

SHTargetLowering::SHTargetLowering(const TargetMachine &TM,
                                   const SHSubtarget &STI)
    : TargetLowering(TM, STI), STI(STI) {
  addRegisterClass(MVT::i32, &SH::GPRRegClass);
  computeRegisterProperties(STI.getRegisterInfo());

  setStackPointerRegisterToSaveRestore(SH::R15);
  setBooleanContents(ZeroOrOneBooleanContent);
  setSchedulingPreference(Sched::RegPressure);
  setMinFunctionAlignment(Align(4)); // for the constants
  setMinimumJumpTableEntries(5);
  setJumpIsExpensive(false);

  // Loads sign extend.
  setLoadExtAction(ISD::ZEXTLOAD, MVT::i32, {MVT::i8, MVT::i16}, Custom);
  for (auto Ext : {ISD::EXTLOAD, ISD::SEXTLOAD, ISD::ZEXTLOAD})
    setLoadExtAction(Ext, MVT::i32, MVT::i1, Promote);
  setTruncStoreAction(MVT::i32, MVT::i1, Expand);
  for (MVT VT : {MVT::i8, MVT::i16, MVT::i32}) {
    setIndexedLoadAction(ISD::POST_INC, VT, Legal);
    setIndexedStoreAction(ISD::PRE_DEC, VT, Legal);
  }

  setOperationAction({ISD::GlobalAddress, ISD::ExternalSymbol,
                      ISD::BlockAddress, ISD::ConstantPool, ISD::JumpTable},
                     MVT::i32, Custom);

  setOperationAction({ISD::SETCC, ISD::SELECT_CC, ISD::BR_CC}, MVT::i32,
                     Custom);
  setOperationAction(ISD::SELECT, MVT::i32, Expand);
  setOperationAction({ISD::BRCOND, ISD::BR_JT}, MVT::Other, Expand);

  setOperationAction(
      {ISD::UADDO, ISD::USUBO, ISD::UADDO_CARRY, ISD::USUBO_CARRY}, MVT::i32,
      Custom);

  setOperationAction({ISD::UMUL_LOHI, ISD::SMUL_LOHI, ISD::MUL}, MVT::i32,
                     Legal);
  setOperationAction({ISD::MULHU, ISD::MULHS}, MVT::i32, Expand);
  if (STI.hasDiv()) {
    setOperationAction({ISD::UDIVREM, ISD::SDIVREM}, MVT::i32, Legal);
    setOperationAction({ISD::UDIV, ISD::SDIV, ISD::UREM, ISD::SREM}, MVT::i32,
                       Expand);
  } else {
    setOperationAction({ISD::UDIVREM, ISD::SDIVREM}, MVT::i32, Expand);
    setOperationAction({ISD::UDIV, ISD::SDIV}, MVT::i32, LibCall);
    setOperationAction({ISD::UREM, ISD::SREM}, MVT::i32, Custom);
  }

  LegalizeAction Shift = STI.hasShad() ? Legal : Custom;
  setOperationAction({ISD::SHL, ISD::SRL, ISD::SRA}, MVT::i32, Shift);
  // Without a dynamic shift these are calls of __ashldi3 and so on.
  setOperationAction({ISD::SHL_PARTS, ISD::SRL_PARTS, ISD::SRA_PARTS}, MVT::i32,
                     STI.hasShad() ? Custom : Expand);
  setOperationAction({ISD::ROTL, ISD::ROTR}, MVT::i32,
                     STI.hasRotv() ? Legal : Custom);

  setOperationAction({ISD::CTPOP, ISD::CTLZ, ISD::CTTZ, ISD::BITREVERSE},
                     MVT::i32, Expand);
  setOperationAction(ISD::BSWAP, MVT::i32, Legal);
  setOperationAction(ISD::SIGN_EXTEND_INREG, MVT::i1, Expand);
  setOperationAction(ISD::SIGN_EXTEND_INREG, {MVT::i8, MVT::i16}, Legal);

  setOperationAction(ISD::DYNAMIC_STACKALLOC, MVT::i32, Expand);
  setOperationAction({ISD::STACKSAVE, ISD::STACKRESTORE, ISD::VAARG,
                      ISD::VACOPY, ISD::VAEND, ISD::PREFETCH},
                     MVT::Other, Expand);
  setOperationAction(ISD::VASTART, MVT::Other, Custom);
  setOperationAction({ISD::FRAMEADDR, ISD::RETURNADDR}, MVT::i32, Custom);
  setOperationAction(ISD::TRAP, MVT::Other, Legal);

  // Aligned loads and stores are atomic. The rest takes cas.l, or the
  // __sync_* functions, as with GCC.
  setMaxAtomicSizeInBitsSupported(32);
  setMinCmpXchgSizeInBits(STI.hasCas() ? 32 : 0);
  setOperationAction(ISD::ATOMIC_FENCE, MVT::Other, Legal);
  if (STI.hasCas())
    setOperationAction(
        {ISD::ATOMIC_CMP_SWAP, ISD::ATOMIC_CMP_SWAP_WITH_SUCCESS}, MVT::i32,
        Custom);
  else
    for (MVT VT : {MVT::i8, MVT::i16, MVT::i32}) {
      setOperationAction(ISD::ATOMIC_CMP_SWAP_WITH_SUCCESS, VT, Expand);
      setOperationAction(
          {ISD::ATOMIC_CMP_SWAP, ISD::ATOMIC_SWAP, ISD::ATOMIC_LOAD_ADD,
           ISD::ATOMIC_LOAD_SUB, ISD::ATOMIC_LOAD_AND, ISD::ATOMIC_LOAD_OR,
           ISD::ATOMIC_LOAD_XOR, ISD::ATOMIC_LOAD_NAND, ISD::ATOMIC_LOAD_MIN,
           ISD::ATOMIC_LOAD_MAX, ISD::ATOMIC_LOAD_UMIN, ISD::ATOMIC_LOAD_UMAX},
          VT, LibCall);
    }

  setTargetDAGCombine({ISD::ADD, ISD::SUB, ISD::XOR, ISD::SIGN_EXTEND_INREG});
  if (STI.hasHobicomFpu())
    setTargetDAGCombine({ISD::FADD, ISD::FSUB, ISD::FMUL, ISD::FDIV, ISD::FSQRT,
                         ISD::FMA, ISD::FMINNUM, ISD::FMAXNUM, ISD::SINT_TO_FP,
                         ISD::UINT_TO_FP, ISD::FP_TO_SINT, ISD::FP_TO_UINT,
                         ISD::SETCC, ISD::SELECT_CC, ISD::BR_CC});
}

void SHTargetLowering::finalizeLowering(MachineFunction &MF) const {
  MF.getFrameInfo().computeMaxCallFrameSize(MF);
  TargetLowering::finalizeLowering(MF);
}

TargetLowering::AtomicExpansionKind
SHTargetLowering::shouldExpandAtomicRMWInIR(const AtomicRMWInst *RMW) const {
  if (STI.hasCas())
    return AtomicExpansionKind::CmpXChg;
  switch (RMW->getOperation()) {
  case AtomicRMWInst::Xchg:
  case AtomicRMWInst::Add:
  case AtomicRMWInst::Sub:
  case AtomicRMWInst::And:
  case AtomicRMWInst::Or:
  case AtomicRMWInst::Xor:
  case AtomicRMWInst::Nand:
    return AtomicExpansionKind::None;
  default: // __sync_val_compare_and_swap_N
    return AtomicExpansionKind::CmpXChg;
  }
}

//===----------------------------------------------------------------------===//
// Addresses
//===----------------------------------------------------------------------===//

bool SHTargetLowering::isLegalAddressingMode(const DataLayout &DL,
                                             const AddrMode &AM, Type *Ty,
                                             unsigned, Instruction *) const {
  if (AM.BaseGV || AM.ScalableOffset)
    return false;
  if (AM.Scale == 1)
    return AM.HasBaseReg && AM.BaseOffs == 0; // @(r0,Rn)
  if (AM.Scale)
    return false;
  if (AM.BaseOffs == 0)
    return true;
  if (!Ty->isSized())
    return false;
  int64_t Size = DL.getTypeStoreSize(Ty).getKnownMinValue();
  int64_t Unit = std::min<int64_t>(PowerOf2Ceil(Size), 4);
  return Unit && AM.BaseOffs > 0 && AM.BaseOffs % Unit == 0 &&
         AM.BaseOffs + Size <= 16 * Unit;
}

static bool isIndexedAccess(SDNode *N, bool Load, EVT &VT, SDValue &Ptr) {
  if (auto *LD = dyn_cast<LoadSDNode>(N)) {
    if (!Load || LD->getExtensionType() == ISD::ZEXTLOAD)
      return false;
    Ptr = LD->getBasePtr();
  } else if (auto *ST = dyn_cast<StoreSDNode>(N)) {
    // mov.l Rn,@-Rn does not do what is wanted.
    if (Load || ST->getValue() == ST->getBasePtr())
      return false;
    Ptr = ST->getBasePtr();
  } else {
    return false;
  }
  VT = cast<MemSDNode>(N)->getMemoryVT();
  return VT == MVT::i8 || VT == MVT::i16 || VT == MVT::i32;
}

bool SHTargetLowering::getPostIndexedAddressParts(SDNode *N, SDNode *Op,
                                                  SDValue &Base, SDValue &Offset,
                                                  ISD::MemIndexedMode &AM,
                                                  SelectionDAG &) const {
  EVT VT;
  SDValue Ptr;
  if (!isIndexedAccess(N, /*Load=*/true, VT, Ptr) ||
      Op->getOpcode() != ISD::ADD)
    return false;
  auto *C = dyn_cast<ConstantSDNode>(Op->getOperand(1));
  if (!C || C->getSExtValue() != int64_t(VT.getStoreSize().getFixedValue()) ||
      Op->getOperand(0) != Ptr)
    return false;
  Base = Ptr;
  Offset = Op->getOperand(1);
  AM = ISD::POST_INC;
  return true;
}

bool SHTargetLowering::getPreIndexedAddressParts(SDNode *N, SDValue &Base,
                                                 SDValue &Offset,
                                                 ISD::MemIndexedMode &AM,
                                                 SelectionDAG &DAG) const {
  EVT VT;
  SDValue Ptr;
  if (!isIndexedAccess(N, /*Load=*/false, VT, Ptr) ||
      Ptr.getOpcode() != ISD::ADD)
    return false;
  auto *C = dyn_cast<ConstantSDNode>(Ptr.getOperand(1));
  int64_t Size = VT.getStoreSize().getFixedValue();
  if (!C || C->getSExtValue() != -Size ||
      cast<StoreSDNode>(N)->getValue() == Ptr.getOperand(0))
    return false;
  Base = Ptr.getOperand(0);
  Offset = DAG.getConstant(Size, SDLoc(N), MVT::i32);
  AM = ISD::PRE_DEC;
  return true;
}

bool SHTargetLowering::decomposeMulByConstant(LLVMContext &, EVT VT,
                                              SDValue C) const {
  auto *N = dyn_cast<ConstantSDNode>(C);
  if (!N || VT != MVT::i32)
    return false;
  // One or two shifts and an addition against mov, mul.l and sts.
  APInt V = N->getAPIntValue();
  for (const APInt &P : {V - 1, V + 1})
    if (P.isPowerOf2() && is_contained({1, 2, 3, 8, 16}, P.logBase2()))
      return true;
  return false;
}

//===----------------------------------------------------------------------===//
// Comparisons
//===----------------------------------------------------------------------===//

SDValue SHTargetLowering::getT(SDValue L, SDValue R, ISD::CondCode CC,
                               bool &Inv, const SDLoc &DL,
                               SelectionDAG &DAG) const {
  if (isa<ConstantSDNode>(L) && !isa<ConstantSDNode>(R)) {
    std::swap(L, R);
    CC = ISD::getSetCCSwappedOperands(CC);
  }
  auto *RC = dyn_cast<ConstantSDNode>(R);
  auto Is = [&](int64_t V) { return RC && RC->getSExtValue() == V; };
  auto Node = [&](unsigned Opc, SDValue A, SDValue B = SDValue()) {
    return B ? DAG.getNode(Opc, DL, MVT::i32, A, B)
             : DAG.getNode(Opc, DL, MVT::i32, A);
  };

  Inv = false;
  switch (CC) {
  case ISD::SETNE:
    Inv = true;
    [[fallthrough]];
  case ISD::SETEQ:
    // A comparison of a comparison.
    if (L.getOpcode() == ISD::SETCC && (Is(0) || Is(1)) &&
        L.getOperand(0).getValueType() == MVT::i32) {
      bool Inv2;
      SDValue T = getT(L.getOperand(0), L.getOperand(1),
                       cast<CondCodeSDNode>(L.getOperand(2))->get(), Inv2, DL,
                       DAG);
      Inv = Inv ^ Inv2 ^ Is(0);
      return T;
    }
    if (Is(0)) {
      if (L.getOpcode() == ISD::AND)
        return Node(SHISD::TST, L.getOperand(0), L.getOperand(1));
      return Node(SHISD::TST, L, L);
    }
    return Node(SHISD::CMPEQ, L, R);
  case ISD::SETLE:
    Inv = true;
    [[fallthrough]];
  case ISD::SETGT:
    if (Is(0))
      return Node(SHISD::CMPPL, L);
    if (Is(-1))
      return Node(SHISD::CMPPZ, L);
    return Node(SHISD::CMPGT, L, R);
  case ISD::SETLT:
    Inv = true;
    [[fallthrough]];
  case ISD::SETGE:
    if (Is(0))
      return Node(SHISD::CMPPZ, L);
    if (Is(1))
      return Node(SHISD::CMPPL, L);
    return Node(SHISD::CMPGE, L, R);
  case ISD::SETULE:
    Inv = true;
    [[fallthrough]];
  case ISD::SETUGT:
    return Node(SHISD::CMPHI, L, R);
  case ISD::SETULT:
    Inv = true;
    [[fallthrough]];
  case ISD::SETUGE:
    return Node(SHISD::CMPHS, L, R);
  default:
    llvm_unreachable("not an integer comparison");
  }
}

SDValue SHTargetLowering::lowerSelectCC(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  bool Inv;
  SDValue T = getT(Op.getOperand(0), Op.getOperand(1),
                   cast<CondCodeSDNode>(Op.getOperand(4))->get(), Inv, DL, DAG);
  SDValue A = Op.getOperand(2), B = Op.getOperand(3);
  if (Inv)
    std::swap(A, B);
  if (isNullConstant(A) && isAllOnesConstant(B))
    return DAG.getNode(ISD::ADD, DL, MVT::i32,
                       DAG.getNode(SHISD::MOVT, DL, MVT::i32, T),
                       DAG.getAllOnesConstant(DL, MVT::i32));
  if (isAllOnesConstant(A) && isNullConstant(B))
    return DAG.getNode(SHISD::MASKT, DL, MVT::i32, T);
  if (isOneConstant(A) && isNullConstant(B))
    return DAG.getNode(SHISD::MOVT, DL, MVT::i32, T);
  if (isNullConstant(A) && isOneConstant(B))
    return DAG.getNode(SHISD::NOTT, DL, MVT::i32, T);
  return DAG.getNode(SHISD::SELECT, DL, MVT::i32, A, B,
                     DAG.getTargetConstant(0, DL, MVT::i32), T);
}

SDValue SHTargetLowering::lowerCarryOp(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  unsigned Opc = Op.getOpcode();
  bool Sub = Opc == ISD::USUBO || Opc == ISD::USUBO_CARRY;
  SDValue In = Opc == ISD::UADDO || Opc == ISD::USUBO
                   ? DAG.getNode(SHISD::CLRT, DL, MVT::i32)
                   : DAG.getNode(SHISD::CMPPL, DL, MVT::i32, Op.getOperand(2));
  SDValue R = DAG.getNode(Sub ? SHISD::SUBC : SHISD::ADDC, DL,
                          DAG.getVTList(MVT::i32, MVT::i32), Op.getOperand(0),
                          Op.getOperand(1), In);
  SDValue Out = DAG.getNode(SHISD::MOVT, DL, MVT::i32, R.getValue(1));
  return DAG.getMergeValues({R, Out}, DL);
}

//===----------------------------------------------------------------------===//
// Shifts and division
//===----------------------------------------------------------------------===//

// There is no dynamic shift.
SDValue SHTargetLowering::lowerShift(SDValue Op, SelectionDAG &DAG) const {
  if (isa<ConstantSDNode>(Op.getOperand(1)))
    return Op;
  RTLIB::Libcall LC = Op.getOpcode() == ISD::SHL   ? RTLIB::SHL_I32
                      : Op.getOpcode() == ISD::SRL ? RTLIB::SRL_I32
                                                   : RTLIB::SRA_I32;
  MakeLibCallOptions Options;
  return makeLibCall(DAG, LC, MVT::i32, {Op.getOperand(0), Op.getOperand(1)},
                     Options, SDLoc(Op))
      .first;
}

SDValue SHTargetLowering::lowerRotate(SDValue Op, SelectionDAG &DAG) const {
  SDValue X = Op.getOperand(0), N = Op.getOperand(1);
  if (isa<ConstantSDNode>(N))
    return Op;
  // Not in the form that would be recognized as a rotate again.
  SDLoc DL(Op);
  bool Left = Op.getOpcode() == ISD::ROTL;
  unsigned Fwd = Left ? ISD::SHL : ISD::SRL, Back = Left ? ISD::SRL : ISD::SHL;
  SDValue M = DAG.getConstant(31, DL, MVT::i32);
  N = DAG.getNode(ISD::AND, DL, MVT::i32, N, M);
  SDValue A = DAG.getNode(Fwd, DL, MVT::i32, X, N);
  SDValue B = DAG.getNode(Back, DL, MVT::i32, X,
                          DAG.getConstant(1, DL, MVT::i32));
  B = DAG.getNode(Back, DL, MVT::i32, B,
                  DAG.getNode(ISD::XOR, DL, MVT::i32, N, M));
  return DAG.getNode(ISD::OR, DL, MVT::i32, A, B);
}

SDValue SHTargetLowering::lowerRem(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  SDValue A = Op.getOperand(0), B = Op.getOperand(1);
  SDValue Q = DAG.getNode(Op.getOpcode() == ISD::SREM ? ISD::SDIV : ISD::UDIV,
                          DL, MVT::i32, A, B);
  return DAG.getNode(ISD::SUB, DL, MVT::i32, A,
                     DAG.getNode(ISD::MUL, DL, MVT::i32, Q, B));
}

SDValue SHTargetLowering::lowerCmpSwap(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  auto *N = cast<AtomicSDNode>(Op);
  SDValue R = DAG.getMemIntrinsicNode(
      SHISD::CAS, DL, DAG.getVTList(MVT::i32, MVT::i32, MVT::Other),
      {N->getChain(), N->getBasePtr(), Op.getOperand(2), Op.getOperand(3)},
      MVT::i32, N->getMemOperand());
  if (Op.getOpcode() == ISD::ATOMIC_CMP_SWAP)
    return DAG.getMergeValues({R, R.getValue(2)}, DL);
  return DAG.getMergeValues(
      {R, DAG.getNode(SHISD::MOVT, DL, MVT::i32, R.getValue(1)), R.getValue(2)},
      DL);
}

SDValue SHTargetLowering::LowerOperation(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  auto Addr = [&](SDValue A) {
    return DAG.getNode(SHISD::ADDR, DL, MVT::i32, A);
  };
  MachineFunction &MF = DAG.getMachineFunction();
  switch (Op.getOpcode()) {
  case ISD::GlobalAddress: {
    auto *G = cast<GlobalAddressSDNode>(Op);
    if (G->getGlobal()->isThreadLocal())
      DAG.getContext()->diagnose(DiagnosticInfoUnsupported(
          MF.getFunction(), "thread-local variables are not supported",
          DL.getDebugLoc()));
    return Addr(DAG.getTargetGlobalAddress(G->getGlobal(), DL, MVT::i32,
                                           G->getOffset()));
  }
  case ISD::ExternalSymbol:
    return Addr(DAG.getTargetExternalSymbol(
        cast<ExternalSymbolSDNode>(Op)->getSymbol(), MVT::i32));
  case ISD::BlockAddress: {
    auto *B = cast<BlockAddressSDNode>(Op);
    return Addr(DAG.getTargetBlockAddress(B->getBlockAddress(), MVT::i32,
                                          B->getOffset()));
  }
  case ISD::ConstantPool: {
    auto *C = cast<ConstantPoolSDNode>(Op);
    return Addr(DAG.getTargetConstantPool(C->getConstVal(), MVT::i32,
                                          C->getAlign(), C->getOffset()));
  }
  case ISD::JumpTable:
    return Addr(DAG.getTargetJumpTable(cast<JumpTableSDNode>(Op)->getIndex(),
                                       MVT::i32));
  case ISD::LOAD: {
    // Say that it sign extends: a comparison might do without the rest.
    auto *LD = cast<LoadSDNode>(Op);
    SDValue V = DAG.getExtLoad(ISD::SEXTLOAD, DL, MVT::i32, LD->getChain(),
                               LD->getBasePtr(), LD->getMemoryVT(),
                               LD->getMemOperand());
    return DAG.getMergeValues(
        {DAG.getZeroExtendInReg(V, DL, LD->getMemoryVT()), V.getValue(1)}, DL);
  }
  case ISD::SETCC: {
    bool Inv;
    SDValue T = getT(Op.getOperand(0), Op.getOperand(1),
                     cast<CondCodeSDNode>(Op.getOperand(2))->get(), Inv, DL,
                     DAG);
    return DAG.getNode(Inv ? SHISD::NOTT : SHISD::MOVT, DL, MVT::i32, T);
  }
  case ISD::SELECT_CC:
    return lowerSelectCC(Op, DAG);
  case ISD::BR_CC: {
    bool Inv;
    SDValue T = getT(Op.getOperand(2), Op.getOperand(3),
                     cast<CondCodeSDNode>(Op.getOperand(1))->get(), Inv, DL,
                     DAG);
    return DAG.getNode(Inv ? SHISD::BF : SHISD::BT, DL, MVT::Other,
                       Op.getOperand(0), Op.getOperand(4), T);
  }
  case ISD::UADDO:
  case ISD::USUBO:
  case ISD::UADDO_CARRY:
  case ISD::USUBO_CARRY:
    return lowerCarryOp(Op, DAG);
  case ISD::SHL:
  case ISD::SRL:
  case ISD::SRA:
    return lowerShift(Op, DAG);
  case ISD::SHL_PARTS:
  case ISD::SRL_PARTS:
  case ISD::SRA_PARTS: {
    SDValue Lo, Hi;
    expandShiftParts(Op.getNode(), Lo, Hi, DAG);
    return DAG.getMergeValues({Lo, Hi}, DL);
  }
  case ISD::ROTL:
  case ISD::ROTR:
    return lowerRotate(Op, DAG);
  case ISD::SREM:
  case ISD::UREM:
    return lowerRem(Op, DAG);
  case ISD::ATOMIC_CMP_SWAP:
  case ISD::ATOMIC_CMP_SWAP_WITH_SUCCESS:
    return lowerCmpSwap(Op, DAG);
  case ISD::VASTART: {
    SDValue FI = DAG.getFrameIndex(
        MF.getInfo<SHMachineFunctionInfo>()->getVarArgsFrameIndex(), MVT::i32);
    const Value *SV = cast<SrcValueSDNode>(Op.getOperand(2))->getValue();
    return DAG.getStore(Op.getOperand(0), DL, FI, Op.getOperand(1),
                        MachinePointerInfo(SV));
  }
  case ISD::FRAMEADDR:
    MF.getFrameInfo().setFrameAddressIsTaken(true);
    if (Op.getConstantOperandVal(0))
      return DAG.getConstant(0, DL, MVT::i32);
    return DAG.getCopyFromReg(DAG.getEntryNode(), DL, SHFrameLowering::FP,
                              MVT::i32);
  case ISD::RETURNADDR: {
    MF.getFrameInfo().setReturnAddressIsTaken(true);
    if (Op.getConstantOperandVal(0))
      return DAG.getConstant(0, DL, MVT::i32);
    Register R = MF.addLiveIn(SH::PR, &SH::GPRRegClass);
    return DAG.getCopyFromReg(DAG.getEntryNode(), DL, R, MVT::i32);
  }
  default:
    llvm_unreachable("unexpected node to lower");
  }
}

void SHTargetLowering::ReplaceNodeResults(SDNode *, SmallVectorImpl<SDValue> &,
                                          SelectionDAG &) const {
  // Let the generic code do it.
}

//===----------------------------------------------------------------------===//
// Combines
//===----------------------------------------------------------------------===//

void SHTargetLowering::computeKnownBitsForTargetNode(const SDValue Op,
                                                     KnownBits &Known,
                                                     const APInt &,
                                                     const SelectionDAG &DAG,
                                                     unsigned Depth) const {
  Known.resetAll();
  switch (Op.getOpcode()) {
  case SHISD::MOVT:
  case SHISD::NOTT:
    Known.Zero.setBitsFrom(1);
    break;
  case SHISD::SELECT: {
    Known = DAG.computeKnownBits(Op.getOperand(0), Depth + 1);
    Known = Known.intersectWith(
        DAG.computeKnownBits(Op.getOperand(1), Depth + 1));
    break;
  }
  default:
    break;
  }
}

unsigned SHTargetLowering::ComputeNumSignBitsForTargetNode(
    SDValue Op, const APInt &, const SelectionDAG &DAG, unsigned Depth) const {
  switch (Op.getOpcode()) {
  case SHISD::MASKT:
    return 32;
  case SHISD::SELECT:
    return std::min(DAG.ComputeNumSignBits(Op.getOperand(0), Depth + 1),
                    DAG.ComputeNumSignBits(Op.getOperand(1), Depth + 1));
  default:
    return 1;
  }
}

bool SHTargetLowering::isFMAFasterThanFMulAndFAdd(const MachineFunction &,
                                                  EVT VT) const {
  return STI.hasHobicomFpu() && VT == MVT::f32;
}

// Operations on float for the FPU. The type is not legal: this has to come before
// they become calls.
SDValue SHTargetLowering::combineFloat(SDNode *N, SelectionDAG &DAG) const {
  SDLoc DL(N);
  EVT VT = N->getValueType(0);
  // CTL: the operation, then what kind of it. 1 is the rounding of a cast in C.
  auto Fpu = [&](unsigned Ctl, ArrayRef<SDValue> Args) {
    SmallVector<SDValue, 6> Ops{
        DAG.getTargetConstant(Ctl & 15, DL, MVT::i32),
        DAG.getConstant(Ctl, DL, MVT::i32),
        DAG.getConstant(0x02000060, DL, MVT::i32)};
    for (SDValue A : Args)
      Ops.push_back(DAG.getBitcast(MVT::i32, A));
    static const unsigned Opcodes[] = {SHISD::FPU1, SHISD::FPU2, SHISD::FPU3};
    return DAG.getNode(Opcodes[Args.size() - 1], DL, MVT::i32, Ops);
  };
  auto Float = [&](unsigned Ctl, ArrayRef<SDValue> Args) {
    return DAG.getBitcast(MVT::f32, Fpu(Ctl, Args));
  };
  // The result is not zero if the comparison holds, or if it does not (Inv).
  auto Compare = [&](SDValue A, SDValue B, ISD::CondCode CC, bool &Inv) {
    constexpr unsigned LE = 0x0a, LT = 0x1a, EQ = 0x2a;
    Inv = false;
    switch (CC) {
    case ISD::SETUNE:
    case ISD::SETNE:
      Inv = true;
      [[fallthrough]];
    case ISD::SETOEQ:
    case ISD::SETEQ:
      return Fpu(EQ, {A, B});
    case ISD::SETUGE:
      Inv = true;
      [[fallthrough]];
    case ISD::SETOLT:
    case ISD::SETLT:
      return Fpu(LT, {A, B});
    case ISD::SETUGT:
      Inv = true;
      [[fallthrough]];
    case ISD::SETOLE:
    case ISD::SETLE:
      return Fpu(LE, {A, B});
    case ISD::SETULE:
      Inv = true;
      [[fallthrough]];
    case ISD::SETOGT:
    case ISD::SETGT:
      return Fpu(LT, {B, A});
    case ISD::SETULT:
      Inv = true;
      [[fallthrough]];
    case ISD::SETOGE:
    case ISD::SETGE:
      return Fpu(LE, {B, A});
    case ISD::SETUEQ:
      Inv = true;
      [[fallthrough]];
    case ISD::SETONE:
      return DAG.getNode(ISD::OR, DL, MVT::i32, Fpu(LT, {A, B}),
                         Fpu(LT, {B, A}));
    case ISD::SETUO:
      Inv = true;
      [[fallthrough]];
    case ISD::SETO:
      if (A == B)
        return Fpu(EQ, {A, A});
      return DAG.getNode(ISD::AND, DL, MVT::i32, Fpu(EQ, {A, A}),
                         Fpu(EQ, {B, B}));
    default:
      return SDValue();
    }
  };

  switch (N->getOpcode()) {
  case ISD::FADD:
  case ISD::FSUB:
  case ISD::FMUL:
  case ISD::FDIV: {
    if (VT != MVT::f32)
      break;
    unsigned Opc = N->getOpcode();
    return Float(Opc == ISD::FADD   ? 0
                 : Opc == ISD::FSUB ? 1
                 : Opc == ISD::FMUL ? 2
                                    : 3,
                 {N->getOperand(0), N->getOperand(1)});
  }
  case ISD::FSQRT:
    if (VT == MVT::f32)
      return Float(4, {N->getOperand(0)});
    break;
  case ISD::FMINNUM:
  case ISD::FMAXNUM:
    if (VT == MVT::f32)
      return Float(N->getOpcode() == ISD::FMINNUM ? 0x0b : 0x1b,
                   {N->getOperand(0), N->getOperand(1)});
    break;
  case ISD::FMA: {
    if (VT != MVT::f32)
      break;
    SDValue A = N->getOperand(0), B = N->getOperand(1), C = N->getOperand(2);
    bool NegP = false, NegC = false;
    auto Strip = [](SDValue &V, bool &Neg) {
      if (V.getOpcode() == ISD::FNEG) {
        V = V.getOperand(0);
        Neg = !Neg;
      }
    };
    Strip(A, NegP);
    Strip(B, NegP);
    Strip(C, NegC);
    // 7 is -(a*b)-c and 8 is -(a*b)+c, also for the sign of a zero.
    return Float(NegP ? (NegC ? 7 : 8) : (NegC ? 6 : 5), {A, B, C});
  }
  case ISD::SINT_TO_FP:
  case ISD::UINT_TO_FP: {
    SDValue X = N->getOperand(0);
    if (VT != MVT::f32 || !X.getValueType().isScalarInteger() ||
        X.getValueType().getSizeInBits() > 32)
      break;
    bool Signed = N->getOpcode() == ISD::SINT_TO_FP;
    if (X.getValueType() != MVT::i32) {
      X = DAG.getNode(Signed ? ISD::SIGN_EXTEND : ISD::ZERO_EXTEND, DL, MVT::i32,
                      X);
      Signed = true;
    }
    return Float(Signed ? 0x00d : 0x10d, {X});
  }
  case ISD::FP_TO_SINT:
  case ISD::FP_TO_UINT: {
    if (N->getOperand(0).getValueType() != MVT::f32 || !VT.isScalarInteger() ||
        VT.getSizeInBits() > 32)
      break;
    // All values of a smaller unsigned type fit into the signed one.
    bool Signed = N->getOpcode() == ISD::FP_TO_SINT || VT != MVT::i32;
    return DAG.getZExtOrTrunc(Fpu(Signed ? 0x01e : 0x11e, {N->getOperand(0)}), DL,
                              VT);
  }
  case ISD::SETCC:
  case ISD::SELECT_CC:
  case ISD::BR_CC: {
    unsigned First = N->getOpcode() == ISD::BR_CC ? 2 : 0;
    if (N->getOperand(First).getValueType() != MVT::f32)
      break;
    unsigned CCNo = N->getOpcode() == ISD::SETCC   ? 2
                    : N->getOpcode() == ISD::BR_CC ? 1
                                                   : 4;
    bool Inv;
    SDValue R = Compare(N->getOperand(First), N->getOperand(First + 1),
                        cast<CondCodeSDNode>(N->getOperand(CCNo))->get(), Inv);
    if (!R)
      break;
    SmallVector<SDValue, 5> Ops(N->op_values());
    Ops[First] = R;
    Ops[First + 1] = DAG.getConstant(0, DL, MVT::i32);
    Ops[CCNo] = DAG.getCondCode(Inv ? ISD::SETEQ : ISD::SETNE);
    return DAG.getNode(N->getOpcode(), DL, N->getVTList(), Ops);
  }
  default:
    break;
  }
  return SDValue();
}

SDValue SHTargetLowering::PerformDAGCombine(SDNode *N,
                                            DAGCombinerInfo &DCI) const {
  SelectionDAG &DAG = DCI.DAG;
  SDLoc DL(N);
  if (STI.hasHobicomFpu() && DCI.isBeforeLegalize())
    if (SDValue V = combineFloat(N, DAG))
      return V;
  // tst x,x of a value made from T
  auto Unwrap = [](SDValue T, bool &Inv) {
    if (T.getOpcode() != SHISD::TST || T.getOperand(0) != T.getOperand(1))
      return SDValue();
    SDValue X = T.getOperand(0);
    if (X.getOpcode() != SHISD::MOVT && X.getOpcode() != SHISD::NOTT)
      return SDValue();
    Inv = X.getOpcode() == SHISD::MOVT;
    return X.getOperand(0);
  };
  // x if V is the low 8 or 16 bits of a value x that is their sign extension.
  auto LowPart = [&](SDValue V, unsigned &Bits) {
    if (V.getOpcode() != ISD::AND)
      return SDValue();
    auto *C = dyn_cast<ConstantSDNode>(V.getOperand(1));
    if (!C || (C->getZExtValue() != 0xff && C->getZExtValue() != 0xffff))
      return SDValue();
    Bits = C->getZExtValue() == 0xff ? 8 : 16;
    if (DAG.ComputeNumSignBits(V.getOperand(0)) <= 32 - Bits)
      return SDValue();
    return V.getOperand(0);
  };
  bool Inv;
  unsigned Bits;
  switch (N->getOpcode()) {
  case SHISD::TST: {
    SDValue A = N->getOperand(0);
    if (A != N->getOperand(1) || A.getOpcode() != ISD::AND)
      break;
    if (SDValue X = LowPart(A, Bits))
      return DAG.getNode(SHISD::TST, DL, MVT::i32, X, X);
    // Both uses are from here.
    if (A->use_size() == 2)
      return DAG.getNode(SHISD::TST, DL, MVT::i32, A.getOperand(0),
                         A.getOperand(1));
    break;
  }
  case SHISD::CMPEQ: {
    SDValue X = LowPart(N->getOperand(0), Bits);
    if (!X)
      break;
    if (auto *C = dyn_cast<ConstantSDNode>(N->getOperand(1))) {
      if (C->getZExtValue() >> Bits)
        break;
      return DAG.getNode(
          SHISD::CMPEQ, DL, MVT::i32, X,
          DAG.getSignedConstant(SignExtend64(C->getZExtValue(), Bits), DL,
                                MVT::i32));
    }
    unsigned Bits2;
    SDValue Y = LowPart(N->getOperand(1), Bits2);
    if (Y && Bits == Bits2)
      return DAG.getNode(SHISD::CMPEQ, DL, MVT::i32, X, Y);
    break;
  }
  case SHISD::CMPPL:
    if (N->getOperand(0).getOpcode() == SHISD::MOVT)
      return N->getOperand(0).getOperand(0);
    break;
  case SHISD::BT:
  case SHISD::BF:
    if (SDValue T = Unwrap(N->getOperand(2), Inv))
      return DAG.getNode((N->getOpcode() == SHISD::BT) != Inv ? SHISD::BT
                                                              : SHISD::BF,
                         DL, MVT::Other, N->getOperand(0), N->getOperand(1), T);
    break;
  case SHISD::SELECT:
    if (N->getOperand(0) == N->getOperand(1))
      return N->getOperand(0);
    if (SDValue T = Unwrap(N->getOperand(3), Inv))
      return DAG.getNode(SHISD::SELECT, DL, MVT::i32, N->getOperand(Inv ? 1 : 0),
                         N->getOperand(Inv ? 0 : 1), N->getOperand(2), T);
    break;
  case SHISD::MOVT:
  case SHISD::NOTT:
    if (SDValue T = Unwrap(N->getOperand(0), Inv))
      return DAG.getNode((N->getOpcode() == SHISD::MOVT) != Inv ? SHISD::MOVT
                                                                : SHISD::NOTT,
                         DL, MVT::i32, T);
    break;
  case ISD::SUB:
  case ISD::SIGN_EXTEND_INREG: {
    // 0 - T
    SDValue X = N->getOperand(N->getOpcode() == ISD::SUB ? 1 : 0);
    if (N->getOpcode() == ISD::SUB
            ? !isNullConstant(N->getOperand(0))
            : cast<VTSDNode>(N->getOperand(1))->getVT() != MVT::i1)
      break;
    if (X.getOpcode() == SHISD::MOVT)
      return DAG.getNode(SHISD::MASKT, DL, MVT::i32, X.getOperand(0));
    if (X.getOpcode() == SHISD::NOTT)
      return DAG.getNode(ISD::ADD, DL, MVT::i32,
                         DAG.getNode(SHISD::MOVT, DL, MVT::i32, X.getOperand(0)),
                         DAG.getAllOnesConstant(DL, MVT::i32));
    break;
  }
  case ISD::XOR: {
    SDValue X = N->getOperand(0);
    if (isOneConstant(N->getOperand(1)) &&
        (X.getOpcode() == SHISD::MOVT || X.getOpcode() == SHISD::NOTT))
      return DAG.getNode(X.getOpcode() == SHISD::MOVT ? SHISD::NOTT
                                                      : SHISD::MOVT,
                         DL, MVT::i32, X.getOperand(0));
    break;
  }
  case ISD::ADD: {
    // Put the offset into the constant when a displacement would not do.
    SDValue A = N->getOperand(0);
    auto *C = dyn_cast<ConstantSDNode>(N->getOperand(1));
    if (!C || A.getOpcode() != SHISD::ADDR)
      break;
    auto *G = dyn_cast<GlobalAddressSDNode>(A.getOperand(0));
    int64_t Off = C->getSExtValue();
    if (!G || (!A.hasOneUse() && Off >= -128 && Off <= 127))
      break;
    return DAG.getNode(SHISD::ADDR, DL, MVT::i32,
                       DAG.getTargetGlobalAddress(G->getGlobal(), DL, MVT::i32,
                                                  G->getOffset() + Off));
  }
  default:
    break;
  }
  return SDValue();
}

//===----------------------------------------------------------------------===//
// SELECT
//===----------------------------------------------------------------------===//

MachineBasicBlock *
SHTargetLowering::EmitInstrWithCustomInserter(MachineInstr &MI,
                                              MachineBasicBlock *MBB) const {
  assert(MI.getOpcode() == SH::SELECT && "unexpected instruction");
  const TargetInstrInfo &TII = *STI.getInstrInfo();
  const TargetRegisterInfo *TRI = STI.getRegisterInfo();
  MachineFunction *MF = MBB->getParent();
  DebugLoc DL = MI.getDebugLoc();

  // Take the ones that follow with the same T along.
  MachineBasicBlock::iterator First = MI.getIterator(), Last = std::next(First);
  while (Last != MBB->end() && Last->getOpcode() == SH::SELECT)
    ++Last;

  // Is T still needed?
  bool LiveT = false, Known = false;
  for (auto I = Last; I != MBB->end() && !Known; ++I) {
    if (I->readsRegister(SH::T, TRI))
      LiveT = Known = true;
    else if (I->modifiesRegister(SH::T, TRI))
      Known = true;
  }
  if (!Known)
    for (MachineBasicBlock *S : MBB->successors())
      LiveT |= S->isLiveIn(SH::T);

  MachineBasicBlock *False = MF->CreateMachineBasicBlock(MBB->getBasicBlock());
  MachineBasicBlock *Sink = MF->CreateMachineBasicBlock(MBB->getBasicBlock());
  MachineFunction::iterator Where = std::next(MBB->getIterator());
  MF->insert(Where, False);
  MF->insert(Where, Sink);
  // Some of the arguments of a call may be on the stack already.
  unsigned CallFrameSize = TII.getCallFrameSizeAt(MI);
  False->setCallFrameSize(CallFrameSize);
  Sink->setCallFrameSize(CallFrameSize);
  Sink->splice(Sink->begin(), MBB, Last, MBB->end());
  Sink->transferSuccessorsAndUpdatePHIs(MBB);
  Last = MBB->end(); // it went to the other block
  if (LiveT) {
    False->addLiveIn(SH::T);
    Sink->addLiveIn(SH::T);
  }

  // A later SELECT can use the result of an earlier one.
  DenseMap<Register, std::pair<Register, Register>> Map;
  MachineBasicBlock::iterator PhiPos = Sink->begin();
  for (auto I = First; I != Last; ++I) {
    Register D = I->getOperand(0).getReg();
    Register A = I->getOperand(1).getReg(), B = I->getOperand(2).getReg();
    if (auto It = Map.find(A); It != Map.end())
      A = It->second.first;
    if (auto It = Map.find(B); It != Map.end())
      B = It->second.second;
    BuildMI(*Sink, PhiPos, DL, TII.get(TargetOpcode::PHI), D)
        .addReg(A)
        .addMBB(MBB)
        .addReg(B)
        .addMBB(False);
    Map[D] = {A, B};
  }
  MBB->erase(First, Last);
  BuildMI(MBB, DL, TII.get(SH::BT)).addMBB(Sink);
  MBB->addSuccessor(False);
  MBB->addSuccessor(Sink);
  False->addSuccessor(Sink);
  return Sink;
}

//===----------------------------------------------------------------------===//
// Inline assembly
//===----------------------------------------------------------------------===//

TargetLowering::ConstraintType
SHTargetLowering::getConstraintType(StringRef C) const {
  if (C == "I08" || C == "K08")
    return C_Immediate;
  if (C.size() == 1)
    switch (C[0]) {
    case 'z':
    case 'l':
    case 't':
      return C_Register;
    case 'x':
      return C_RegisterClass;
    default:
      break;
    }
  return TargetLowering::getConstraintType(C);
}

std::pair<unsigned, const TargetRegisterClass *>
SHTargetLowering::getRegForInlineAsmConstraint(const TargetRegisterInfo *TRI,
                                               StringRef C, MVT VT) const {
  if (C.size() == 1)
    switch (C[0]) {
    case 'r':
      return {0U, &SH::GPRRegClass};
    case 'z':
      return {SH::R0, &SH::GR0RegClass};
    case 'x':
      return {0U, &SH::MACRegClass};
    case 'l':
      return {SH::PR, &SH::PRRRegClass};
    case 't':
      return {SH::T, &SH::TRRegClass};
    default:
      break;
    }
  if (C.equals_insensitive("{memory}") || C.equals_insensitive("{cc}"))
    return TargetLowering::getRegForInlineAsmConstraint(TRI, C, VT);
  auto R = TargetLowering::getRegForInlineAsmConstraint(TRI, C, VT);
  // Not one of the smaller classes: a value of type i64 takes two registers.
  if (R.second && SH::GPRRegClass.contains(R.first))
    R.second = &SH::GPRRegClass;
  return R;
}

void SHTargetLowering::LowerAsmOperandForConstraint(SDValue Op, StringRef C,
                                                    std::vector<SDValue> &Ops,
                                                    SelectionDAG &DAG) const {
  if (C == "I08" || C == "K08") {
    if (auto *N = dyn_cast<ConstantSDNode>(Op)) {
      int64_t V = C == "I08" ? N->getSExtValue() : int64_t(N->getZExtValue());
      if (C == "I08" ? isInt<8>(V) : isUInt<8>(V))
        Ops.push_back(DAG.getTargetConstant(V, SDLoc(Op), MVT::i32));
    }
    return;
  }
  TargetLowering::LowerAsmOperandForConstraint(Op, C, Ops, DAG);
}

Register SHTargetLowering::getRegisterByName(const char *Name, LLT,
                                             const MachineFunction &) const {
  Register R = StringSwitch<Register>(Name)
                   .Cases({"r15", "sp"}, SH::R15)
                   .Case("r14", SH::R14)
                   .Case("gbr", SH::GBR)
                   .Case("vbr", SH::VBR)
                   .Case("sr", SH::SR)
                   .Default(Register());
  if (!R)
    report_fatal_error(Twine("invalid register name for a global variable: ") +
                       Name);
  return R;
}

//===----------------------------------------------------------------------===//
// Calls
//===----------------------------------------------------------------------===//

SDValue SHTargetLowering::LowerFormalArguments(
    SDValue Chain, CallingConv::ID CallConv, bool IsVarArg,
    const SmallVectorImpl<ISD::InputArg> &Ins, const SDLoc &DL,
    SelectionDAG &DAG, SmallVectorImpl<SDValue> &InVals) const {
  MachineFunction &MF = DAG.getMachineFunction();
  MachineFrameInfo &MFI = MF.getFrameInfo();
  auto *Info = MF.getInfo<SHMachineFunctionInfo>();

  if (MF.getFunction().hasFnAttribute("interrupt") && !Ins.empty())
    report_fatal_error("an interrupt handler cannot have arguments");

  SmallVector<CCValAssign, 16> ArgLocs;
  CCState CCInfo(CallConv, IsVarArg, MF, ArgLocs, *DAG.getContext());
  CCInfo.AnalyzeFormalArguments(Ins, CC_SH);

  for (unsigned I = 0, E = ArgLocs.size(); I != E; ++I) {
    const CCValAssign &VA = ArgLocs[I];
    ISD::ArgFlagsTy Flags = Ins[I].Flags;
    if (Flags.isByVal()) {
      int FI = MFI.CreateFixedObject(std::max(Flags.getByValSize(), 1u),
                                     VA.getLocMemOffset(),
                                     /*IsImmutable=*/false);
      InVals.push_back(DAG.getFrameIndex(FI, MVT::i32));
      continue;
    }
    SDValue V;
    if (VA.isRegLoc()) {
      Register VReg = MF.addLiveIn(VA.getLocReg(), &SH::GPRRegClass);
      V = DAG.getCopyFromReg(Chain, DL, VReg, MVT::i32);
      if (Flags.isSRet()) {
        // It is also the result.
        Register R = MF.getRegInfo().createVirtualRegister(&SH::GPRRegClass);
        Info->setSRetReg(R);
        Chain = DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Chain,
                            DAG.getCopyToReg(DAG.getEntryNode(), DL, R, V));
      }
    } else {
      int FI = MFI.CreateFixedObject(4, VA.getLocMemOffset(),
                                     /*IsImmutable=*/true);
      V = DAG.getLoad(MVT::i32, DL, Chain, DAG.getFrameIndex(FI, MVT::i32),
                      MachinePointerInfo::getFixedStack(MF, FI));
    }
    if (VA.getLocInfo() != CCValAssign::Full) {
      if (VA.getLocInfo() == CCValAssign::SExt)
        V = DAG.getNode(ISD::AssertSext, DL, MVT::i32, V,
                        DAG.getValueType(VA.getValVT()));
      else if (VA.getLocInfo() == CCValAssign::ZExt)
        V = DAG.getNode(ISD::AssertZext, DL, MVT::i32, V,
                        DAG.getValueType(VA.getValVT()));
      V = DAG.getNode(ISD::TRUNCATE, DL, VA.getValVT(), V);
    }
    InVals.push_back(V);
  }

  if (IsVarArg) {
    // Store the registers with unnamed arguments right below the ones on the
    // stack.
    static const MCPhysReg Regs[] = {SH::R4, SH::R5, SH::R6, SH::R7};
    unsigned N = CCInfo.getFirstUnallocated(Regs);
    int First = 0;
    if (N == 4)
      First = MFI.CreateFixedObject(4, CCInfo.getStackSize(),
                                    /*IsImmutable=*/true);
    SmallVector<SDValue, 4> Chains{Chain};
    for (unsigned I = N; I != 4; ++I) {
      int FI = MFI.CreateFixedObject(4, -4 * int(4 - I), /*IsImmutable=*/false);
      if (I == N)
        First = FI;
      Register VReg = MF.addLiveIn(Regs[I], &SH::GPRRegClass);
      SDValue V = DAG.getCopyFromReg(Chain, DL, VReg, MVT::i32);
      Chains.push_back(DAG.getStore(V.getValue(1), DL, V,
                                    DAG.getFrameIndex(FI, MVT::i32),
                                    MachinePointerInfo()));
    }
    Info->setVarArgsFrameIndex(First);
    Info->setVarArgsSaveSize(4 * (4 - N));
    Chain = DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Chains);
  }
  return Chain;
}

bool SHTargetLowering::mayBeEmittedAsTailCall(const CallInst *CI) const {
  return CI->isTailCall();
}

SDValue SHTargetLowering::LowerCall(TargetLowering::CallLoweringInfo &CLI,
                                    SmallVectorImpl<SDValue> &InVals) const {
  SelectionDAG &DAG = CLI.DAG;
  SDLoc &DL = CLI.DL;
  SDValue Chain = CLI.Chain;
  SDValue Callee = CLI.Callee;
  MachineFunction &MF = DAG.getMachineFunction();

  SmallVector<CCValAssign, 16> ArgLocs;
  CCState CCInfo(CLI.CallConv, CLI.IsVarArg, MF, ArgLocs, *DAG.getContext());
  CCInfo.AnalyzeCallOperands(CLI.Outs, CC_SH);
  unsigned NumBytes = alignTo(CCInfo.getStackSize(), 4);

  if (CLI.IsTailCall) {
    CLI.IsTailCall =
        NumBytes == 0 && !MF.getFunction().hasFnAttribute("interrupt") &&
        !MF.getInfo<SHMachineFunctionInfo>()->getSRetReg() &&
        none_of(CLI.Outs, [](const ISD::OutputArg &O) {
          return O.Flags.isByVal() || O.Flags.isSRet();
        });
    if (!CLI.IsTailCall && CLI.CB && CLI.CB->isMustTailCall())
      report_fatal_error("cannot make this musttail call a jump");
  }
  bool Tail = CLI.IsTailCall;

  if (!Tail)
    Chain = DAG.getCALLSEQ_START(Chain, NumBytes, 0, DL);

  SmallVector<std::pair<Register, SDValue>, 8> Regs;
  SmallVector<SDValue, 8> Stores;
  SDValue SP;
  for (unsigned I = 0, E = ArgLocs.size(); I != E; ++I) {
    const CCValAssign &VA = ArgLocs[I];
    SDValue V = CLI.OutVals[I];
    switch (VA.getLocInfo()) {
    case CCValAssign::SExt:
      V = DAG.getNode(ISD::SIGN_EXTEND, DL, VA.getLocVT(), V);
      break;
    case CCValAssign::ZExt:
      V = DAG.getNode(ISD::ZERO_EXTEND, DL, VA.getLocVT(), V);
      break;
    case CCValAssign::AExt:
      V = DAG.getNode(ISD::ANY_EXTEND, DL, VA.getLocVT(), V);
      break;
    default:
      break;
    }
    if (VA.isRegLoc()) {
      Regs.push_back({VA.getLocReg(), V});
      continue;
    }
    if (!SP)
      SP = DAG.getCopyFromReg(Chain, DL, SH::R15, MVT::i32);
    SDValue Addr =
        DAG.getNode(ISD::ADD, DL, MVT::i32, SP,
                    DAG.getConstant(VA.getLocMemOffset(), DL, MVT::i32));
    auto PI = MachinePointerInfo::getStack(MF, VA.getLocMemOffset());
    ISD::ArgFlagsTy Flags = CLI.Outs[I].Flags;
    if (Flags.isByVal())
      // Inline: a call of memcpy in the middle of this one would be wrong.
      Stores.push_back(DAG.getMemcpy(
          Chain, DL, Addr, V,
          DAG.getConstant(Flags.getByValSize(), DL, MVT::i32), Align(4),
          Flags.getNonZeroByValAlign(), /*isVol=*/false, /*AlwaysInline=*/true,
          /*CI=*/nullptr, std::nullopt, PI, MachinePointerInfo()));
    else
      Stores.push_back(DAG.getStore(Chain, DL, V, Addr, PI));
  }
  if (!Stores.empty())
    Chain = DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Stores);

  if (auto *G = dyn_cast<GlobalAddressSDNode>(Callee))
    Callee = DAG.getNode(SHISD::ADDR, DL, MVT::i32,
                         DAG.getTargetGlobalAddress(G->getGlobal(), DL,
                                                    MVT::i32, G->getOffset()));
  else if (auto *S = dyn_cast<ExternalSymbolSDNode>(Callee))
    Callee = DAG.getNode(SHISD::ADDR, DL, MVT::i32,
                         DAG.getTargetExternalSymbol(S->getSymbol(), MVT::i32));

  SDValue Glue;
  for (auto &[Reg, V] : Regs) {
    Chain = DAG.getCopyToReg(Chain, DL, Reg, V, Glue);
    Glue = Chain.getValue(1);
  }
  SmallVector<SDValue, 8> Ops{Chain, Callee};
  for (auto &[Reg, V] : Regs)
    Ops.push_back(DAG.getRegister(Reg, MVT::i32));
  Ops.push_back(DAG.getRegisterMask(
      STI.getRegisterInfo()->getCallPreservedMask(MF, CLI.CallConv)));
  if (Glue)
    Ops.push_back(Glue);
  if (Tail) {
    MF.getFrameInfo().setHasTailCall();
    return DAG.getNode(SHISD::TAILCALL, DL, MVT::Other, Ops);
  }
  Chain = DAG.getNode(SHISD::CALL, DL, {MVT::Other, MVT::Glue}, Ops);
  Glue = Chain.getValue(1);
  Chain = DAG.getCALLSEQ_END(Chain, NumBytes, 0, Glue, DL);
  Glue = Chain.getValue(1);

  SmallVector<CCValAssign, 4> RVLocs;
  CCState RetInfo(CLI.CallConv, CLI.IsVarArg, MF, RVLocs, *DAG.getContext());
  RetInfo.AnalyzeCallResult(CLI.Ins, RetCC_SH);
  for (const CCValAssign &VA : RVLocs) {
    SDValue V =
        DAG.getCopyFromReg(Chain, DL, VA.getLocReg(), VA.getLocVT(), Glue);
    Chain = V.getValue(1);
    Glue = V.getValue(2);
    if (VA.getLocInfo() == CCValAssign::SExt)
      V = DAG.getNode(ISD::AssertSext, DL, MVT::i32, V,
                      DAG.getValueType(VA.getValVT()));
    else if (VA.getLocInfo() == CCValAssign::ZExt)
      V = DAG.getNode(ISD::AssertZext, DL, MVT::i32, V,
                      DAG.getValueType(VA.getValVT()));
    if (VA.getLocInfo() != CCValAssign::Full)
      V = DAG.getNode(ISD::TRUNCATE, DL, VA.getValVT(), V);
    InVals.push_back(V);
  }
  return Chain;
}

bool SHTargetLowering::CanLowerReturn(
    CallingConv::ID CallConv, MachineFunction &MF, bool IsVarArg,
    const SmallVectorImpl<ISD::OutputArg> &Outs, LLVMContext &Context,
    const Type *) const {
  SmallVector<CCValAssign, 4> RVLocs;
  CCState CCInfo(CallConv, IsVarArg, MF, RVLocs, Context);
  return CCInfo.CheckReturn(Outs, RetCC_SH);
}

SDValue SHTargetLowering::LowerReturn(
    SDValue Chain, CallingConv::ID CallConv, bool IsVarArg,
    const SmallVectorImpl<ISD::OutputArg> &Outs,
    const SmallVectorImpl<SDValue> &OutVals, const SDLoc &DL,
    SelectionDAG &DAG) const {
  MachineFunction &MF = DAG.getMachineFunction();
  if (MF.getFunction().hasFnAttribute("interrupt")) {
    if (!Outs.empty())
      report_fatal_error("an interrupt handler cannot have a result");
    return DAG.getNode(SHISD::RTE, DL, MVT::Other, Chain);
  }
  SmallVector<CCValAssign, 4> RVLocs;
  CCState CCInfo(CallConv, IsVarArg, MF, RVLocs, *DAG.getContext());
  CCInfo.AnalyzeReturn(Outs, RetCC_SH);

  SDValue Glue;
  SmallVector<SDValue, 4> Ops{Chain};
  auto Return = [&](Register Reg, SDValue V) {
    Chain = DAG.getCopyToReg(Chain, DL, Reg, V, Glue);
    Glue = Chain.getValue(1);
    Ops.push_back(DAG.getRegister(Reg, MVT::i32));
  };
  if (Register R = MF.getInfo<SHMachineFunctionInfo>()->getSRetReg()) {
    SDValue V = DAG.getCopyFromReg(Chain, DL, R, MVT::i32);
    Chain = V.getValue(1);
    Return(SH::R0, V);
  } else {
    for (unsigned I = 0, E = RVLocs.size(); I != E; ++I) {
      const CCValAssign &VA = RVLocs[I];
      SDValue V = OutVals[I];
      if (VA.getLocInfo() != CCValAssign::Full)
        V = DAG.getNode(VA.getLocInfo() == CCValAssign::SExt ? ISD::SIGN_EXTEND
                        : VA.getLocInfo() == CCValAssign::ZExt
                            ? ISD::ZERO_EXTEND
                            : ISD::ANY_EXTEND,
                        DL, MVT::i32, V);
      Return(VA.getLocReg(), V);
    }
  }
  Ops[0] = Chain;
  if (Glue)
    Ops.push_back(Glue);
  return DAG.getNode(SHISD::RET, DL, MVT::Other, Ops);
}
