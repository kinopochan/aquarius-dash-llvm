//===-- SHMCAsmInfo.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SHMCAsmInfo.h"
#include "llvm/TargetParser/Triple.h"
using namespace llvm;

void SHMCAsmInfo::anchor() {}

SHMCAsmInfo::SHMCAsmInfo(const Triple &, const MCTargetOptions &Options)
    : MCAsmInfoELF(Options) {
  IsLittleEndian = false;
  CodePointerSize = CalleeSaveStackSlotSize = 4;
  MinInstAlignment = 2;
  MaxInstLength = 4;
  CommentString = "!";
  AlignmentIsInBytes = false;
  Data64bitsDirective = nullptr; // GNU as aligns .quad to 8 bytes
  UsesELFSectionDirectiveForBSS = true;
  SupportsDebugInformation = true;
  ExceptionsType = ExceptionHandling::DwarfCFI;
}
