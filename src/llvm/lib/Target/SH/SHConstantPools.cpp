//===-- SHConstantPools.cpp - SuperH ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// Constants that do not fit into an instruction are loaded relative to the PC,
// from at most 1020 bytes further. This pass puts them between the instructions,
// where control does not fall through if possible, and lengthens the branches that
// do not reach their target.
//
// The whole layout is planned on a list of items first. All distances are upper
// bounds. A branch that got longer stays so, hence this ends.
//
#include "SH.h"
#include "SHInstrInfo.h"
#include "SHSubtarget.h"
#include "llvm/ADT/Statistic.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineInstrBundle.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/MC/MCContext.h"
using namespace llvm;

#define DEBUG_TYPE "sh-constant-pools"

STATISTIC(NumEntries, "Number of constants in pools");
STATISTIC(NumForced, "Number of pools that need a jump around them");
STATISTIC(NumRelaxed, "Number of branches made longer");

namespace {

// The limits have some room: a pc-relative load can be 2 bytes off because of the
// alignment of the PC.
constexpr unsigned LoadRange = 1012;
constexpr unsigned ShortLoadRange = 502; // mov.w
constexpr unsigned CondRange = 246;
constexpr unsigned BranchRange = 4080;

enum Length { Short, ViaBra, Far };

struct Item {
  MachineInstr *MI;
  unsigned Block;       // number in the layout
  unsigned Size;        // at Length Short
  int Target = -1;      // the block a branch goes to
  bool Cond = false;
  bool Barrier = false; // control never gets past it
  Length Len = Short;
  bool Half = false;    // loads a constant with mov.w
  unsigned Pos = 0;

  unsigned size() const {
    if (Len == Short)
      return Size;
    // The delay slot, if it has something in it, comes on top of this.
    unsigned Extra = Size - 2;
    if (!Cond) // push r0; load; jmp; pop
      return Extra + 8;
    return Extra + (Len == ViaBra ? 6 : 10);
  }
};

struct Entry {
  MachineOperand Value;
  bool Half;
  MCSymbol *Label = nullptr;
};

struct Pool {
  unsigned After; // comes after this item
  bool Forced;    // needs a jump around it
  SmallVector<unsigned, 16> Entries; // the ones of 2 bytes first
  unsigned Bytes = 0;
  unsigned size() const { return 2 + Bytes + (Forced ? 4 : 0); }
};

class SHConstantPools : public MachineFunctionPass {
  const SHInstrInfo *TII = nullptr;
  MachineFunction *MF = nullptr;
  std::vector<MachineBasicBlock *> Blocks;
  std::vector<Item> Items;
  std::vector<unsigned> FirstItem; // of each block
  std::vector<unsigned> BlockPos;
  std::vector<Entry> Entries;
  std::vector<Pool> Pools;
  std::vector<int> EntryOf; // of each item

public:
  static char ID;
  SHConstantPools() : MachineFunctionPass(ID) {}
  StringRef getPassName() const override { return "SuperH Constant Pools"; }
  MachineFunctionProperties getRequiredProperties() const override {
    return MachineFunctionProperties().setNoVRegs();
  }
  bool runOnMachineFunction(MachineFunction &Fn) override;

private:
  void collect();
  std::optional<MachineOperand> literal(const Item &I) const;
  bool plan();
  bool lengthen();
  void emit();
};
} // namespace

void SHConstantPools::collect() {
  Blocks.clear();
  Items.clear();
  FirstItem.clear();
  MF->RenumberBlocks();
  for (MachineBasicBlock &MBB : *MF) {
    unsigned Block = Blocks.size();
    Blocks.push_back(&MBB);
    FirstItem.push_back(Items.size());
    for (MachineInstr &MI : MBB) { // bundles
      Item I;
      I.MI = &MI;
      I.Block = Block;
      I.Size = 0;
      for (auto J = MI.getIterator(), E = MBB.instr_end(); J != E;) {
        I.Size += J->getOpcode() == SH::MOVi32 ? 2 : TII->getInstSizeInBytes(*J);
        if (++J == E || !J->isInsideBundle())
          break;
      }
      switch (MI.getOpcode()) {
      case SH::MOVi32: {
        const MachineOperand &MO = MI.getOperand(1);
        I.Half = MO.isImm() && isInt<16>(SignExtend64<32>(MO.getImm()));
        break;
      }
      case SH::BT:
      case SH::BF:
      case SH::BTS:
      case SH::BFS:
        I.Cond = true;
        [[fallthrough]];
      case SH::BRA:
        I.Target = MI.getOperand(0).getMBB()->getNumber();
        break;
      default:
        break;
      }
      I.Barrier = MI.getDesc().isBarrier();
      Items.push_back(I);
    }
  }
  FirstItem.push_back(Items.size());
}

std::optional<MachineOperand> SHConstantPools::literal(const Item &I) const {
  if (I.Len == Far)
    return MachineOperand::CreateMBB(Blocks[I.Target]);
  if (I.MI->getOpcode() != SH::MOVi32)
    return std::nullopt;
  const MachineOperand &MO = I.MI->getOperand(1);
  if (MO.isImm())
    return MachineOperand::CreateImm(SignExtend64<32>(MO.getImm()));
  return MO;
}

// Returns false if it has to be done again.
bool SHConstantPools::plan() {
  Entries.clear();
  Pools.clear();
  EntryOf.assign(Items.size(), -1);
  BlockPos.assign(Blocks.size(), 0);

  struct Waiting {
    unsigned Entry;
    unsigned FirstUse; // item
  };
  SmallVector<Waiting, 32> Wait;
  unsigned Pos = 0;
  int LastBarrier = -1; // item, with something waiting before it

  // Where a pool has to begin at the latest.
  auto Deadline = [&] {
    unsigned D = ~0U, Halves = 0, Words = 0;
    for (const Waiting &W : Wait)
      Halves += Entries[W.Entry].Half;
    unsigned FirstWord = alignTo(2 * Halves, 4);
    Halves = 0;
    for (const Waiting &W : Wait) {
      unsigned Use = Items[W.FirstUse].Pos;
      if (Entries[W.Entry].Half)
        D = std::min(D, Use + ShortLoadRange - 2 * Halves++);
      else
        D = std::min(D, Use + LoadRange - FirstWord - 4 * Words++);
    }
    return D;
  };
  auto Dump = [&](unsigned After, bool Forced) {
    Pool P;
    P.After = After;
    P.Forced = Forced;
    for (const Waiting &W : Wait)
      if (Entries[W.Entry].Half)
        P.Entries.push_back(W.Entry);
    P.Bytes = alignTo(2 * P.Entries.size(), 4);
    for (const Waiting &W : Wait)
      if (!Entries[W.Entry].Half) {
        P.Entries.push_back(W.Entry);
        P.Bytes += 4;
      }
    Pools.push_back(P);
    Wait.clear();
    LastBarrier = -1;
    Pos += P.size();
  };

  for (unsigned N = 0, E = Items.size(); N != E;) {
    Item &I = Items[N];
    unsigned Start = Pos;
    if (FirstItem[I.Block] == N)
      Start += Blocks[I.Block]->getAlignment().value() - 1;
    std::optional<MachineOperand> Lit = literal(I);

    // Is there room for this one, and then for a jump and the padding?
    if (!Wait.empty() && Start + I.size() + 6 > Deadline()) {
      if (LastBarrier < 0 &&
          any_of(Wait, [&](auto &W) { return Entries[W.Entry].Half; })) {
        // Words can wait longer, which is better than a jump.
        for (unsigned J = Wait.front().FirstUse; J <= N; ++J)
          Items[J].Half = false;
        return false;
      }
      if (LastBarrier >= 0) {
        // Go back, and take only what was needed until there.
        unsigned B = LastBarrier;
        while (!Wait.empty() && Wait.back().FirstUse > B)
          Wait.pop_back();
        for (unsigned J = B + 1; J <= N; ++J)
          EntryOf[J] = -1;
        Pos = Items[B].Pos + Items[B].size();
        Dump(B, false);
        N = B + 1;
      } else {
        // Not before the first item: Wait would be empty.
        Dump(N - 1, true);
      }
      continue;
    }

    I.Pos = Start;
    Pos = Start + I.size();
    if (Lit) {
      auto *W = find_if(Wait, [&](const Waiting &W) {
        return Entries[W.Entry].Half == I.Half &&
               Entries[W.Entry].Value.isIdenticalTo(*Lit);
      });
      if (W == Wait.end()) {
        Entries.push_back({*Lit, I.Half});
        Wait.push_back({unsigned(Entries.size() - 1), N});
        EntryOf[N] = Entries.size() - 1;
      } else {
        EntryOf[N] = W->Entry;
      }
    }
    if (I.Barrier && FirstItem[I.Block + 1] == N + 1 && !Wait.empty())
      LastBarrier = N;
    ++N;
  }
  if (!Wait.empty())
    Dump(Items.size() - 1, false);

  // The positions of the blocks, including the empty ones.
  unsigned Next = Pos;
  for (unsigned B = Blocks.size(); B--;) {
    if (FirstItem[B] != FirstItem[B + 1])
      Next = Items[FirstItem[B]].Pos;
    BlockPos[B] = Next;
  }
  return true;
}

// Returns true if a branch had to become longer.
bool SHConstantPools::lengthen() {
  bool Changed = false;
  for (Item &I : Items) {
    if (I.Target < 0 || I.Len == Far)
      continue;
    unsigned To = BlockPos[I.Target];
    unsigned Dist = To > I.Pos ? To - I.Pos : I.Pos + I.size() - To;
    Length Need = I.Cond && Dist <= CondRange ? Short
                  : Dist <= BranchRange       ? (I.Cond ? ViaBra : Short)
                                              : Far;
    if (Need > I.Len) {
      I.Len = Need;
      ++NumRelaxed;
      Changed = true;
    }
  }
  return Changed;
}

void SHConstantPools::emit() {
  for (Entry &E : Entries)
    E.Label = MF->getContext().createTempSymbol("LIT", true);
  auto Load = [&](MachineBasicBlock &MBB, MachineBasicBlock::iterator I,
                  const DebugLoc &DL, Register R, unsigned Item) {
    MachineInstrBuilder MIB =
        BuildMI(MBB, I, DL,
                TII->get(Items[Item].Half ? SH::MOVW_PC : SH::MOVL_PC), R)
            .add(MachineOperand::CreateMCSymbol(Entries[EntryOf[Item]].Label));
    MachineBasicBlock::instr_iterator It = MIB->getIterator();
    return It;
  };
  // A new block for all that comes after I.
  auto Split = [&](MachineBasicBlock &MBB, MachineBasicBlock::iterator After) {
    MachineBasicBlock *New = MF->CreateMachineBasicBlock(MBB.getBasicBlock());
    MF->insert(std::next(MBB.getIterator()), New);
    New->splice(New->begin(), &MBB, After, MBB.end());
    New->transferSuccessorsAndUpdatePHIs(&MBB);
    MBB.addSuccessor(New);
    // A conditional branch can be what MBB ends with now.
    for (MachineInstr &T : MBB)
      if (T.isConditionalBranch()) {
        MachineBasicBlock *To = T.getOperand(0).getMBB();
        if (!MBB.isSuccessor(To))
          MBB.addSuccessor(To);
        if (New->isSuccessor(To) && !New->isLayoutSuccessor(To) &&
            none_of(*New, [&](const MachineInstr &MI) {
              return MI.isBranch() && MI.getOperand(0).isMBB() &&
                     MI.getOperand(0).getMBB() == To;
            }))
          New->removeSuccessor(To);
      }
    return New;
  };
  auto Jump = [&](MachineBasicBlock &MBB, MachineBasicBlock *To,
                  const DebugLoc &DL) {
    MachineInstr *Br = BuildMI(&MBB, DL, TII->get(SH::BRA)).addMBB(To);
    BuildMI(&MBB, DL, TII->get(SH::NOP));
    MIBundleBuilder(MBB, Br, MBB.end());
  };
  // Jumps to any distance, leaving every register alone.
  auto FarJump = [&](MachineBasicBlock &MBB, MachineBasicBlock *To,
                     const DebugLoc &DL, unsigned Item) {
    To->setMachineBlockAddressTaken();
    BuildMI(&MBB, DL, TII->get(SH::MOVL_Sdec), SH::R15)
        .addReg(SH::R0)
        .addReg(SH::R15);
    Load(MBB, MBB.end(), DL, SH::R0, Item);
    MachineInstr *Br = BuildMI(&MBB, DL, TII->get(SH::JMP)).addReg(SH::R0);
    BuildMI(&MBB, DL, TII->get(SH::MOVL_Linc), SH::R0)
        .addReg(SH::R15, RegState::Define)
        .addReg(SH::R15);
    MIBundleBuilder(MBB, Br, MBB.end());
  };

  auto FarBra = [&](MachineBasicBlock &MBB, MachineInstr &MI,
                    MachineBasicBlock *To, const DebugLoc &DL, unsigned Item) {
    MachineBasicBlock::instr_iterator Slot = std::next(MI.getIterator());
    if (Slot->getOpcode() == SH::NOP) {
      Slot->eraseFromBundle();
      MI.eraseFromBundle();
    } else {
      MachineInstr *S = Slot->removeFromBundle();
      MI.eraseFromBundle();
      MBB.push_back(S);
    }
    FarJump(MBB, To, DL, Item);
  };

  // From the end, so that the blocks of the items before stay as they are.
  int NextPool = Pools.size() - 1;
  for (unsigned N = Items.size(); N--;) {
    Item &I = Items[N];
    MachineInstr &MI = *I.MI;
    MachineBasicBlock &MBB = *MI.getParent();
    DebugLoc DL = MI.getDebugLoc();
    MachineBasicBlock::iterator Next = std::next(MachineBasicBlock::iterator(MI));

    if (NextPool >= 0 && Pools[NextPool].After == N) {
      const Pool &P = Pools[NextPool--];
      MachineBasicBlock *PB = MF->CreateMachineBasicBlock(MBB.getBasicBlock());
      if (P.Forced) {
        MachineBasicBlock *Rest = Split(MBB, Next);
        Jump(MBB, Rest, DL);
        ++NumForced;
      }
      MF->insert(std::next(MBB.getIterator()), PB);
      PB->setAlignment(Align(4));
      unsigned Halves = 0;
      for (unsigned E : P.Entries) {
        if (Entries[E].Half)
          ++Halves;
        else if (Halves & 1) {
          BuildMI(PB, DebugLoc(), TII->get(SH::NOP));
          Halves = 0;
        }
        BuildMI(PB, DebugLoc(), TII->get(SH::POOL_ENTRY))
            .add(MachineOperand::CreateMCSymbol(Entries[E].Label))
            .add(Entries[E].Value)
            .addImm(Entries[E].Half ? 2 : 4);
        ++NumEntries;
      }
      Next = std::next(MachineBasicBlock::iterator(MI));
    }

    if (MI.getOpcode() == SH::MOVi32) {
      Load(MBB, MI, DL, MI.getOperand(0).getReg(), N);
      MI.eraseFromParent();
      continue;
    }
    if (I.Len == Short)
      continue;

    MachineBasicBlock *To = Blocks[I.Target];
    if (I.Cond) {
      // bf skip; bra To; nop; skip:
      // The slot goes with the short branch and is executed either way.
      MachineBasicBlock *Mid = Split(MBB, Next);
      MachineBasicBlock *Skip = MF->CreateMachineBasicBlock(MBB.getBasicBlock());
      MF->insert(std::next(Mid->getIterator()), Skip);
      Skip->splice(Skip->begin(), Mid, Mid->begin(), Mid->end());
      Skip->transferSuccessorsAndUpdatePHIs(Mid);
      unsigned Opc = MI.getOpcode();
      MI.setDesc(TII->get(Opc == SH::BT    ? SH::BF
                          : Opc == SH::BF  ? SH::BT
                          : Opc == SH::BTS ? SH::BFS
                                           : SH::BTS));
      MI.getOperand(0).setMBB(Skip);
      MBB.removeSuccessor(To);
      MBB.addSuccessor(Skip);
      Mid->addSuccessor(To);
      if (I.Len == ViaBra)
        Jump(*Mid, To, DL);
      else
        FarJump(*Mid, To, DL, N);
      continue;
    }
    // bra: its slot goes first. If a conditional branch is before it, it needs a
    // block of its own.
    if (MI.getIterator() != MBB.instr_begin() &&
        std::prev(MachineBasicBlock::iterator(MI))->isConditionalBranch()) {
      MachineBasicBlock *New = Split(MBB, MI);
      FarBra(*New, MI, To, DL, N);
    } else {
      FarBra(MBB, MI, To, DL, N);
    }
  }
}

bool SHConstantPools::runOnMachineFunction(MachineFunction &Fn) {
  MF = &Fn;
  TII = Fn.getSubtarget<SHSubtarget>().getInstrInfo();
  collect();
  if (Items.empty())
    return false;
  do
    while (!plan())
      ;
  while (lengthen());
  // The live-in lists of the new blocks would be missing.
  MF->getRegInfo().invalidateLiveness();
  emit();
  MF->RenumberBlocks();
  return true;
}

char SHConstantPools::ID = 0;

INITIALIZE_PASS(SHConstantPools, DEBUG_TYPE, "SuperH Constant Pools", false,
                false)

FunctionPass *llvm::createSHConstantPoolsPass() {
  return new SHConstantPools();
}
