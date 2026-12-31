//===- SH.cpp -------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// SuperH, big endian. Static linking only.
//
// The relocations are RELA, but GNU as for sh-elf leaves a part of the addend
// in the section, and GNU ld adds both. Do the same.
//
//===----------------------------------------------------------------------===//

#include "Symbols.h"
#include "Target.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/Support/Endian.h"

using namespace llvm;
using namespace llvm::object;
using namespace llvm::support::endian;
using namespace llvm::ELF;
using namespace lld;
using namespace lld::elf;

namespace {
class SH final : public TargetInfo {
public:
  SH(Ctx &);
  uint32_t calcEFlags() const override { return EF_SH2; }
  RelExpr getRelExpr(RelType type, const Symbol &s,
                     const uint8_t *loc) const override;
  void relocate(uint8_t *loc, const Relocation &rel,
                uint64_t val) const override;
};
} // namespace

SH::SH(Ctx &ctx) : TargetInfo(ctx) {
  symbolicRel = R_SH_DIR32;
  defaultMaxPageSize = 4096;
  defaultImageBase = 0;
  trapInstr = {0xff, 0xff, 0xff, 0xff};
}

RelExpr SH::getRelExpr(RelType type, const Symbol &s,
                       const uint8_t *loc) const {
  switch (type) {
  case R_SH_NONE:
  // Hints for the relaxation of GNU ld.
  case R_SH_USES:
  case R_SH_COUNT:
  case R_SH_ALIGN:
  case R_SH_CODE:
  case R_SH_DATA:
  case R_SH_LABEL:
    return R_NONE;
  case R_SH_DIR32:
    return R_ABS;
  case R_SH_REL32:
  case R_SH_DIR8WPN:
  case R_SH_IND12W:
    return R_PC;
  default:
    Err(ctx) << getErrorLoc(ctx, loc) << "unknown relocation (" << type.v
             << ") against symbol " << &s;
    return R_NONE;
  }
}

void SH::relocate(uint8_t *loc, const Relocation &rel, uint64_t val) const {
  switch (rel.type) {
  case R_SH_DIR32:
  case R_SH_REL32:
    write32be(loc, read32be(loc) + val);
    break;
  case R_SH_DIR8WPN:
    val -= 4;
    checkInt(ctx, loc, val, 9, rel);
    checkAlignment(ctx, loc, val, 2, rel);
    write16be(loc, (read16be(loc) & 0xff00) | ((val >> 1) & 0xff));
    break;
  case R_SH_IND12W:
    val -= 4;
    checkInt(ctx, loc, val, 13, rel);
    checkAlignment(ctx, loc, val, 2, rel);
    write16be(loc, (read16be(loc) & 0xf000) | ((val >> 1) & 0xfff));
    break;
  default:
    llvm_unreachable("unknown relocation");
  }
}

void elf::setSHTargetInfo(Ctx &ctx) { ctx.target.reset(new SH(ctx)); }
