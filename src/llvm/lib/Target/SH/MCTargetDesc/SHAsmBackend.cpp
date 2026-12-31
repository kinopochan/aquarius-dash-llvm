//===-- SHAsmBackend.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SHFixupKinds.h"
#include "SHMCTargetDesc.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCValue.h"
#include "llvm/Support/EndianStream.h"
#include "llvm/Support/MathExtras.h"
using namespace llvm;

namespace {
class SHAsmBackend : public MCAsmBackend {
public:
  SHAsmBackend() : MCAsmBackend(llvm::endianness::big) {}

  std::unique_ptr<MCObjectTargetWriter>
  createObjectTargetWriter() const override {
    return createSHELFObjectWriter();
  }

  MCFixupKindInfo getFixupKindInfo(MCFixupKind Kind) const override {
    static const MCFixupKindInfo Infos[SH::NumTargetFixupKinds] = {
        // name, offset, bits, flags
        {"fixup_br8", 8, 8, 0},
        {"fixup_br12", 4, 12, 0},
        {"fixup_lit2", 8, 8, 0},
        {"fixup_lit4", 8, 8, 0},
    };
    if (Kind < FirstTargetFixupKind)
      return MCAsmBackend::getFixupKindInfo(Kind);
    return Infos[Kind - FirstTargetFixupKind];
  }

  // mov.l @(disp,PC) counts from the PC rounded down to a multiple of 4.
  std::optional<bool> evaluateFixup(const MCFragment &F, MCFixup &Fixup,
                                    MCValue &, uint64_t &Value) override {
    if (unsigned(Fixup.getKind()) == SH::fixup_lit4)
      Value =
          (Asm->getFragmentOffset(F) - Asm->getStretch() + Fixup.getOffset()) %
          4;
    return {};
  }

  // V is the distance from the instruction; the PC is 4 bytes further.
  uint64_t adjust(const MCFixup &Fixup, uint64_t V) const {
    int64_t D = int64_t(V) - 4;
    auto Check = [&](bool InRange, unsigned Align) {
      if (!InRange)
        getContext().reportError(Fixup.getLoc(), "target is out of range");
      else if (D % Align)
        getContext().reportError(Fixup.getLoc(), "target is not aligned");
    };
    switch (unsigned(Fixup.getKind())) {
    default:
      return V;
    case SH::fixup_br8:
      Check(isInt<9>(D), 2);
      return (D >> 1) & 0xff;
    case SH::fixup_br12:
      Check(isInt<13>(D), 2);
      return (D >> 1) & 0xfff;
    case SH::fixup_lit2:
      Check(isUInt<9>(D), 2);
      return (D >> 1) & 0xff;
    case SH::fixup_lit4:
      Check(isUInt<10>(D), 4);
      return (D >> 2) & 0xff;
    }
  }

  void applyFixup(const MCFragment &F, const MCFixup &Fixup,
                  const MCValue &Target, uint8_t *Data, uint64_t Value,
                  bool IsResolved) override {
    maybeAddReloc(F, Fixup, Target, Value, IsResolved);
    if (IsResolved)
      Value = adjust(Fixup, Value);
    else if (Fixup.getKind() >= FirstTargetFixupKind)
      return;
    unsigned NumBytes = Fixup.getKind() >= FirstTargetFixupKind
                            ? 2
                            : getFixupKindInfo(Fixup.getKind()).TargetSize / 8;
    for (unsigned I = 0; I != NumBytes; ++I)
      Data[I] |= uint8_t(Value >> ((NumBytes - 1 - I) * 8));
  }

  unsigned getMinimumNopSize() const override { return 2; }

  bool writeNopData(raw_ostream &OS, uint64_t Count,
                    const MCSubtargetInfo *) const override {
    OS.write_zeros(Count % 2);
    for (Count /= 2; Count; --Count)
      support::endian::write<uint16_t>(OS, 0x0009, llvm::endianness::big);
    return true;
  }
};
} // namespace

MCAsmBackend *llvm::createSHAsmBackend(const Target &, const MCSubtargetInfo &,
                                       const MCRegisterInfo &,
                                       const MCTargetOptions &) {
  return new SHAsmBackend();
}
