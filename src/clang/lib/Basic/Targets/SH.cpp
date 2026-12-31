//===--- SH.cpp - SuperH target feature support ---------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SH.h"
#include "clang/Basic/MacroBuilder.h"
#include "llvm/ADT/StringSwitch.h"

using namespace clang;
using namespace clang::targets;

const char *const SHTargetInfo::GCCRegNames[] = {
    "r0", "r1", "r2",  "r3",  "r4",  "r5",  "r6",  "r7", "r8",   "r9",   "r10",
    "r11", "r12", "r13", "r14", "r15", "pr", "gbr", "vbr", "mach", "macl", "t"};

ArrayRef<const char *> SHTargetInfo::getGCCRegNames() const {
  return llvm::ArrayRef(GCCRegNames);
}

static constexpr llvm::StringLiteral ValidCPUs[] = {{"sh2"}, {"aquarius-dash"}};

bool SHTargetInfo::isValidCPUName(StringRef Name) const {
  return llvm::is_contained(ValidCPUs, Name);
}

void SHTargetInfo::fillValidCPUList(SmallVectorImpl<StringRef> &Values) const {
  Values.append(std::begin(ValidCPUs), std::end(ValidCPUs));
}

bool SHTargetInfo::initFeatureMap(
    llvm::StringMap<bool> &Features, DiagnosticsEngine &Diags, StringRef CPU,
    const std::vector<std::string> &FeaturesVec) const {
  if (CPU == "aquarius-dash")
    for (const char *F : {"div", "shad", "rotv", "cas"})
      Features[F] = true;
  return TargetInfo::initFeatureMap(Features, Diags, CPU, FeaturesVec);
}

bool SHTargetInfo::handleTargetFeatures(std::vector<std::string> &Features,
                                        DiagnosticsEngine &) {
  for (const std::string &F : Features) {
    bool On = F[0] == '+';
    StringRef Name = StringRef(F).drop_front();
    if (Name == "div")
      HasDiv = On;
    else if (Name == "shad")
      HasShad = On;
    else if (Name == "rotv")
      HasRotv = On;
    else if (Name == "cas")
      HasCas = On;
    else if (Name == "hobicom-fpu")
      HasHobicomFpu = On;
  }
  return true;
}

bool SHTargetInfo::hasFeature(StringRef Feature) const {
  return llvm::StringSwitch<bool>(Feature)
      .Case("sh", true)
      .Case("div", HasDiv)
      .Case("shad", HasShad)
      .Case("rotv", HasRotv)
      .Case("cas", HasCas)
      .Case("hobicom-fpu", HasHobicomFpu)
      .Default(false);
}

void SHTargetInfo::getTargetDefines(const LangOptions &,
                                    MacroBuilder &Builder) const {
  Builder.defineMacro("__sh__");
  Builder.defineMacro("__sh2__");
  Builder.defineMacro("__SH2__");
  Builder.defineMacro("__BIG_ENDIAN__");
  if (CPU == "aquarius-dash")
    Builder.defineMacro("__AQUARIUS_DASH__");
  if (HasDiv)
    Builder.defineMacro("__SH_DIV__");
  if (HasShad)
    Builder.defineMacro("__SH_SHAD__");
  if (HasRotv)
    Builder.defineMacro("__SH_ROTV__");
  if (HasHobicomFpu)
    Builder.defineMacro("__HOBICOM_FPU__");
  if (HasCas) {
    Builder.defineMacro("__SH_CAS__");
    for (const char *N : {"1", "2", "4"})
      Builder.defineMacro(Twine("__GCC_HAVE_SYNC_COMPARE_AND_SWAP_") + N);
  }

  // [u]int32_t is a long and the fast types are ints, as in newlib with GCC.
  auto Define = [&](const Twine &Name, const Twine &Value) {
    Builder.undefineMacro(Name);
    Builder.defineMacro(Name, Value);
  };
  for (const char *N : {"32", "_LEAST32"}) {
    Define(Twine("__INT") + N + "_TYPE__", "long int");
    Define(Twine("__UINT") + N + "_TYPE__", "long unsigned int");
    Define(Twine("__INT") + N + "_MAX__", "2147483647L");
    Define(Twine("__UINT") + N + "_MAX__", "4294967295UL");
    Define(Twine("__INT") + N + "_FMTd__", "\"ld\"");
    Define(Twine("__INT") + N + "_FMTi__", "\"li\"");
    Define(Twine("__UINT") + N + "_FMTo__", "\"lo\"");
    Define(Twine("__UINT") + N + "_FMTu__", "\"lu\"");
    Define(Twine("__UINT") + N + "_FMTx__", "\"lx\"");
    Define(Twine("__UINT") + N + "_FMTX__", "\"lX\"");
  }
  Define("__INT32_C_SUFFIX__", "L");
  Define("__UINT32_C_SUFFIX__", "UL");
  for (const char *N : {"8", "16"}) {
    Define(Twine("__INT_FAST") + N + "_TYPE__", "int");
    Define(Twine("__UINT_FAST") + N + "_TYPE__", "unsigned int");
    Define(Twine("__INT_FAST") + N + "_MAX__", "2147483647");
    Define(Twine("__UINT_FAST") + N + "_MAX__", "4294967295U");
    Define(Twine("__INT_FAST") + N + "_WIDTH__", "32");
    Define(Twine("__INT_FAST") + N + "_FMTd__", "\"d\"");
    Define(Twine("__INT_FAST") + N + "_FMTi__", "\"i\"");
    Define(Twine("__UINT_FAST") + N + "_FMTo__", "\"o\"");
    Define(Twine("__UINT_FAST") + N + "_FMTu__", "\"u\"");
    Define(Twine("__UINT_FAST") + N + "_FMTx__", "\"x\"");
    Define(Twine("__UINT_FAST") + N + "_FMTX__", "\"X\"");
  }
}

bool SHTargetInfo::validateAsmConstraint(
    const char *&Name, TargetInfo::ConstraintInfo &Info) const {
  switch (*Name) {
  case 'z': // r0
  case 'x': // mach, macl
  case 'l': // pr
  case 't': // the T bit
    Info.setAllowsRegister();
    return true;
  case 'I': // I08: signed 8 bits
  case 'K': // K08: unsigned 8 bits
    if (Name[1] != '0' || Name[2] != '8')
      return false;
    if (*Name == 'I')
      Info.setRequiresImmediate(-128, 127);
    else
      Info.setRequiresImmediate(0, 255);
    Name += 2;
    return true;
  default:
    return false;
  }
}
