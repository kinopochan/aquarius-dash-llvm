//===-- SHELFObjectWriter.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SHFixupKinds.h"
#include "SHMCTargetDesc.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCValue.h"
using namespace llvm;

namespace {
class SHELFObjectWriter : public MCELFObjectTargetWriter {
public:
  SHELFObjectWriter()
      : MCELFObjectTargetWriter(/*Is64Bit=*/false, ELF::ELFOSABI_NONE,
                                ELF::EM_SH, /*HasRelocationAddend=*/true) {}

  // GNU ld ignores the addend of the relocation.
  bool isAddendInPlace(unsigned Type) const override {
    return Type == ELF::R_SH_DIR32 || Type == ELF::R_SH_REL32;
  }

protected:
  unsigned getRelocType(const MCFixup &Fixup, const MCValue &,
                        bool IsPCRel) const override {
    switch (unsigned(Fixup.getKind())) {
    case FK_Data_4:
      return IsPCRel ? ELF::R_SH_REL32 : ELF::R_SH_DIR32;
    case SH::fixup_br12:
      return ELF::R_SH_IND12W;
    case SH::fixup_br8:
      return ELF::R_SH_DIR8WPN;
    case SH::fixup_lit2:
    case SH::fixup_lit4:
      reportError(Fixup.getLoc(),
                  "a pc-relative load must be in the same section as its data");
      return ELF::R_SH_NONE;
    default:
      reportError(Fixup.getLoc(), "unsupported relocation");
      return ELF::R_SH_NONE;
    }
  }
};
} // namespace

std::unique_ptr<MCObjectTargetWriter> llvm::createSHELFObjectWriter() {
  return std::make_unique<SHELFObjectWriter>();
}
