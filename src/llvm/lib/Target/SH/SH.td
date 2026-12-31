//===-- SH.td - SuperH --*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

include "llvm/Target/Target.td"

// The SH-2 is the base. Everything else is what the Aquarius' core
// (aquarius-dash) adds to it, see aquarius-dash.md of that project.
def FeatureDiv : SubtargetFeature<"div", "HasDiv", "true",
    "DIVU and DIVS, 32-bit division (Aquarius')">;
def FeatureShad : SubtargetFeature<"shad", "HasShad", "true",
    "SHAD and SHLD, dynamic shifts (SH-3, Aquarius')">;
def FeatureRotv : SubtargetFeature<"rotv", "HasRotv", "true",
    "ROTLV and ROTRV, dynamic rotates (Aquarius')">;
def FeatureCas : SubtargetFeature<"cas", "HasCas", "true",
    "CAS.L, compare and swap (J2, Aquarius')">;

// Not a part of the CPU, but there is one next to each.
def FeatureHobicomFpu : SubtargetFeature<"hobicom-fpu", "HasHobicomFpu", "true",
    "Use the FPU at 0x02000060 without calls (no interrupt handler may use it)">;

def HasDiv : Predicate<"Subtarget->hasDiv()">,
             AssemblerPredicate<(all_of FeatureDiv), "div">;
def HasShad : Predicate<"Subtarget->hasShad()">,
              AssemblerPredicate<(all_of FeatureShad), "shad">;
def HasRotv : Predicate<"Subtarget->hasRotv()">,
              AssemblerPredicate<(all_of FeatureRotv), "rotv">;
def HasCas : Predicate<"Subtarget->hasCas()">,
             AssemblerPredicate<(all_of FeatureCas), "cas">;

include "SHRegisterInfo.td"
include "SHCallingConv.td"
include "SHInstrInfo.td"
include "SHSchedule.td"

defm : RemapAllTargetPseudoPointerOperands<GPR>;

def SHInstrInfo : InstrInfo;

def : ProcessorModel<"generic", SHModel, []>;
def : ProcessorModel<"sh2", SHModel, []>;
def : ProcessorModel<"aquarius-dash", SHModel,
                     [FeatureDiv, FeatureShad, FeatureRotv, FeatureCas]>;

def SHAsmWriter : AsmWriter {
  string AsmWriterClassName = "InstPrinter";
}

def SHAsmParser : AsmParser {
  let AllowDuplicateRegisterNames = 1;
  let ShouldEmitMatchRegisterName = 0;
}

def SH : Target {
  let InstructionSet = SHInstrInfo;
  let AssemblyParsers = [SHAsmParser];
  let AssemblyWriters = [SHAsmWriter];
}
