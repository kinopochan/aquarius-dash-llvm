//===-- SHInstPrinter.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SHInstPrinter.h"
#include "SHMCTargetDesc.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/raw_ostream.h"
using namespace llvm;

#define DEBUG_TYPE "asm-printer"

#define PRINT_ALIAS_INSTR
#include "SHGenAsmWriter.inc"

void SHInstPrinter::printRegName(raw_ostream &O, MCRegister Reg) {
  O << getRegisterName(Reg);
}

void SHInstPrinter::printInst(const MCInst *MI, uint64_t Address,
                              StringRef Annot, const MCSubtargetInfo &,
                              raw_ostream &O) {
  if (!printAliasInstr(MI, Address, O))
    printInstruction(MI, Address, O);
  printAnnotation(O, Annot);
}

void SHInstPrinter::printOperand(const MCInst *MI, unsigned OpNo,
                                 raw_ostream &O) {
  const MCOperand &Op = MI->getOperand(OpNo);
  if (Op.isReg())
    printRegName(O, Op.getReg());
  else if (Op.isImm())
    O << Op.getImm();
  else
    MAI.printExpr(O, *Op.getExpr());
}

void SHInstPrinter::printImm(const MCInst *MI, unsigned OpNo, raw_ostream &O) {
  O << '#';
  printOperand(MI, OpNo, O);
}
void SHInstPrinter::printMemR(const MCInst *MI, unsigned OpNo, raw_ostream &O) {
  O << '@';
  printOperand(MI, OpNo, O);
}
void SHInstPrinter::printMemInc(const MCInst *MI, unsigned OpNo,
                                raw_ostream &O) {
  O << '@';
  printOperand(MI, OpNo, O);
  O << '+';
}
void SHInstPrinter::printMemDec(const MCInst *MI, unsigned OpNo,
                                raw_ostream &O) {
  O << "@-";
  printOperand(MI, OpNo, O);
}
void SHInstPrinter::printMemRR(const MCInst *MI, unsigned OpNo,
                               raw_ostream &O) {
  O << "@(r0,";
  printOperand(MI, OpNo, O);
  O << ')';
}
void SHInstPrinter::printMemRI(const MCInst *MI, unsigned OpNo,
                               raw_ostream &O) {
  O << "@(";
  printOperand(MI, OpNo + 1, O);
  O << ',';
  printOperand(MI, OpNo, O);
  O << ')';
}
void SHInstPrinter::printMemGBR(const MCInst *MI, unsigned OpNo,
                                raw_ostream &O) {
  O << "@(";
  printOperand(MI, OpNo, O);
  O << ",gbr)";
}

// The data of a pc-relative load.
void SHInstPrinter::printPCRel(const MCInst *MI, unsigned OpNo, raw_ostream &O) {
  const MCOperand &Op = MI->getOperand(OpNo);
  if (!Op.isImm())
    return printOperand(MI, OpNo, O);
  O << "@(" << Op.getImm() << ",pc)";
}

void SHInstPrinter::printBranchOperand(const MCInst *MI, uint64_t Address,
                                       unsigned OpNo, raw_ostream &O) {
  const MCOperand &Op = MI->getOperand(OpNo);
  if (!Op.isImm())
    return printOperand(MI, OpNo, O);
  if (PrintBranchImmAsAddress)
    O << formatHex(Address + 4 + Op.getImm());
  else
    O << ".+" << 4 + Op.getImm();
}
