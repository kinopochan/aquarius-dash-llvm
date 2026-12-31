//===--- SH.cpp - SuperH ToolChain Implementation ---------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SH.h"
#include "clang/Driver/CommonArgs.h"
#include "clang/Driver/Compilation.h"
#include "clang/Driver/Driver.h"
#include "clang/Driver/InputInfo.h"
#include "clang/Options/Options.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"

using namespace clang::driver;
using namespace clang::driver::toolchains;
using namespace clang::driver::tools;
using namespace clang;
using namespace llvm::opt;

void SHToolChain::AddClangSystemIncludeArgs(const ArgList &DriverArgs,
                                            ArgStringList &CC1Args) const {
  if (DriverArgs.hasArg(options::OPT_nostdinc))
    return;
  if (!DriverArgs.hasArg(options::OPT_nobuiltininc)) {
    SmallString<128> Dir(getDriver().ResourceDir);
    llvm::sys::path::append(Dir, "include");
    addSystemInclude(DriverArgs, CC1Args, Dir);
  }
  if (DriverArgs.hasArg(options::OPT_nostdlibinc))
    return;
  // <prefix>/bin/sh-elf-gcc -> <prefix>/sh-elf/include
  SmallString<128> Dir(getDriver().SysRoot);
  if (Dir.empty()) {
    std::string GCC = GetProgramPath("sh-elf-gcc");
    if (!llvm::sys::path::has_parent_path(GCC))
      return;
    Dir = llvm::sys::path::parent_path(llvm::sys::path::parent_path(GCC));
    llvm::sys::path::append(Dir, "sh-elf");
  }
  llvm::sys::path::append(Dir, "include");
  if (llvm::sys::fs::is_directory(Dir))
    addSystemInclude(DriverArgs, CC1Args, Dir);
}

void SHToolChain::addClangTargetOptions(const ArgList &DriverArgs,
                                        ArgStringList &CC1Args, StringRef,
                                        Action::OffloadKind) const {
  CC1Args.push_back("-nostdsysteminc");
  // newlib's crt0 and the SDK run .ctors / .init_array in their own way; take
  // the section that sh-elf-gcc uses.
  if (!DriverArgs.hasFlag(options::OPT_fuse_init_array,
                          options::OPT_fno_use_init_array, false))
    CC1Args.push_back("-fno-use-init-array");
}

Tool *SHToolChain::buildLinker() const { return new tools::sh::Linker(*this); }

// sh-elf-gcc knows where its libraries, its crt files and its linker are.
void tools::sh::Linker::ConstructJob(Compilation &C, const JobAction &JA,
                                     const InputInfo &Output,
                                     const InputInfoList &Inputs,
                                     const ArgList &Args,
                                     const char *LinkingOutput) const {
  const ToolChain &TC = getToolChain();
  ArgStringList CmdArgs;
  CmdArgs.push_back("-m2");
  CmdArgs.push_back("-mb");
  CmdArgs.push_back("-o");
  CmdArgs.push_back(Output.getFilename());
  Args.addAllArgs(CmdArgs,
                  {options::OPT_nostdlib, options::OPT_nostartfiles,
                   options::OPT_nodefaultlibs, options::OPT_L,
                   options::OPT_T_Group, options::OPT_s, options::OPT_t,
                   options::OPT_r, options::OPT_static, options::OPT_u_Group});
  // LLD is next to clang, where GCC would not look.
  if (Args.getLastArgValue(options::OPT_fuse_ld_EQ) == "lld") {
    CmdArgs.push_back("-fuse-ld=lld");
    CmdArgs.push_back(Args.MakeArgString("-B" + TC.getDriver().Dir));
  }
  // AddLinkerInputs would take the -Wl off.
  for (const InputInfo &II : Inputs) {
    if (II.isFilename()) {
      CmdArgs.push_back(II.getFilename());
      continue;
    }
    if (!II.isInputArg())
      continue;
    const Arg &A = II.getInputArg();
    if (A.getOption().matches(options::OPT_Wl_COMMA) ||
        A.getOption().matches(options::OPT_Xlinker))
      for (const char *V : A.getValues()) {
        CmdArgs.push_back("-Xlinker");
        CmdArgs.push_back(V);
      }
    else
      A.renderAsInput(Args, CmdArgs);
  }
  if (TC.ShouldLinkCXXStdlib(Args))
    CmdArgs.push_back("-lstdc++");
  C.addCommand(std::make_unique<Command>(
      JA, *this, ResponseFileSupport::AtFileCurCP(),
      Args.MakeArgString(TC.GetProgramPath("sh-elf-gcc")), CmdArgs, Inputs,
      Output));
}
