//===-- SHDisassembler.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/SHMCTargetDesc.h"
#include "TargetInfo/SHTargetInfo.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCDecoder.h"
#include "llvm/MC/MCDecoderOps.h"
#include "llvm/MC/MCDisassembler/MCDisassembler.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/MathExtras.h"
using namespace llvm;
using namespace llvm::MCD;

#define DEBUG_TYPE "sh-disassembler"

typedef MCDisassembler::DecodeStatus DecodeStatus;

namespace {
class SHDisassembler : public MCDisassembler {
  std::unique_ptr<const MCInstrInfo> MII;

public:
  SHDisassembler(const MCSubtargetInfo &STI, MCContext &Ctx,
                 const MCInstrInfo *MII)
      : MCDisassembler(STI, Ctx), MII(MII) {}
  DecodeStatus getInstruction(MCInst &Instr, uint64_t &Size,
                              ArrayRef<uint8_t> Bytes, uint64_t Address,
                              raw_ostream &CStream) const override;
};
} // namespace

static DecodeStatus DecodeGPRRegisterClass(MCInst &Inst, unsigned RegNo,
                                           uint64_t, const MCDisassembler *) {
  static const MCPhysReg Regs[] = {
      SH::R0, SH::R1, SH::R2,  SH::R3,  SH::R4,  SH::R5,  SH::R6,  SH::R7,
      SH::R8, SH::R9, SH::R10, SH::R11, SH::R12, SH::R13, SH::R14, SH::R15};
  if (RegNo > 15)
    return MCDisassembler::Fail;
  Inst.addOperand(MCOperand::createReg(Regs[RegNo]));
  return MCDisassembler::Success;
}

static DecodeStatus decodeSImm8(MCInst &Inst, unsigned Imm, uint64_t,
                                const MCDisassembler *) {
  Inst.addOperand(MCOperand::createImm(SignExtend64<8>(Imm)));
  return MCDisassembler::Success;
}

template <unsigned Scale>
static DecodeStatus decodeScaledImm(MCInst &Inst, unsigned Imm, uint64_t,
                                    const MCDisassembler *) {
  Inst.addOperand(MCOperand::createImm(Imm * Scale));
  return MCDisassembler::Success;
}

template <unsigned Bits>
static DecodeStatus decodeBranch(MCInst &Inst, unsigned Imm, uint64_t,
                                 const MCDisassembler *) {
  Inst.addOperand(MCOperand::createImm(SignExtend64<Bits>(Imm) * 2));
  return MCDisassembler::Success;
}

#include "SHGenDisassemblerTables.inc"

DecodeStatus SHDisassembler::getInstruction(MCInst &Instr, uint64_t &Size,
                                            ArrayRef<uint8_t> Bytes,
                                            uint64_t Address,
                                            raw_ostream &) const {
  Size = Bytes.size() < 2 ? 0 : 2;
  if (!Size)
    return MCDisassembler::Fail;
  DecodeStatus R = decodeInstruction(DecoderTableSH16, Instr,
                                     support::endian::read16be(Bytes.data()),
                                     Address, this, STI);
  if (R == MCDisassembler::Fail)
    return R;
  // The operands that can only be r0 are not in the encoding.
  const MCInstrDesc &Desc = MII->get(Instr.getOpcode());
  for (unsigned I = 0, E = Desc.getNumOperands(); I != E; ++I)
    if (Desc.operands()[I].RegClass == SH::GR0RegClassID)
      Instr.insert(Instr.begin() + std::min<size_t>(I, Instr.size()),
                   MCOperand::createReg(SH::R0));
  return R;
}

static MCDisassembler *createSHDisassembler(const Target &T,
                                            const MCSubtargetInfo &STI,
                                            MCContext &Ctx) {
  return new SHDisassembler(STI, Ctx, T.createMCInstrInfo());
}

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeSHDisassembler() {
  TargetRegistry::RegisterMCDisassembler(getTheSHTarget(),
                                         createSHDisassembler);
}
