//===-- SHSubtarget.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SHSubtarget.h"
#include "llvm/MC/TargetRegistry.h"
using namespace llvm;

#define DEBUG_TYPE "sh-subtarget"

#define GET_SUBTARGETINFO_TARGET_DESC
#define GET_SUBTARGETINFO_CTOR
#include "SHGenSubtargetInfo.inc"

void SHSubtarget::anchor() {}

SHSubtarget &SHSubtarget::initialize(StringRef CPU, StringRef FS) {
  if (CPU.empty())
    CPU = "sh2";
  ParseSubtargetFeatures(CPU, /*TuneCPU=*/CPU, FS);
  return *this;
}

SHSubtarget::SHSubtarget(const Triple &TT, StringRef CPU, StringRef FS,
                         const TargetMachine &TM)
    : SHGenSubtargetInfo(TT, CPU.empty() ? "sh2" : CPU,
                         /*TuneCPU=*/CPU.empty() ? "sh2" : CPU, FS),
      InstrInfo(initialize(CPU, FS)), FrameLowering(*this), TLInfo(TM, *this) {}
