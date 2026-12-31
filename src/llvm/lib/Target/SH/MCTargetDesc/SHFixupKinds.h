//===-- SHFixupKinds.h - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SH_MCTARGETDESC_SHFIXUPKINDS_H
#define LLVM_LIB_TARGET_SH_MCTARGETDESC_SHFIXUPKINDS_H

#include "llvm/MC/MCFixup.h"

namespace llvm {
namespace SH {
enum Fixups {
  fixup_br8 = FirstTargetFixupKind, // bt, bf
  fixup_br12,                       // bra, bsr
  fixup_lit2,                       // mov.w @(disp,PC)
  fixup_lit4,                       // mov.l @(disp,PC), mova
  LastTargetFixupKind,
  NumTargetFixupKinds = LastTargetFixupKind - FirstTargetFixupKind
};
} // namespace SH
} // namespace llvm

#endif // LLVM_LIB_TARGET_SH_MCTARGETDESC_SHFIXUPKINDS_H
