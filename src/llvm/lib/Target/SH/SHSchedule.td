//===-- SHSchedule.td - SuperH --*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// One instruction per cycle, in order. A loaded value can be used one cycle
// later than the result of anything else.
def SHModel : SchedMachineModel {
  let IssueWidth = 1;
  let MicroOpBufferSize = 0;
  let LoadLatency = 2;
  let MispredictPenalty = 2; // of a taken branch
  let PostRAScheduler = 0;
  let CompleteModel = 0;
}

let SchedModel = SHModel in {
  def UnitIssue : ProcResource<1> { let BufferSize = 0; }
  class Lat<int n> : SchedWriteRes<[UnitIssue]> { let Latency = n; }
  def Lat2 : Lat<2>;
  def Lat14 : Lat<14>;
  def Lat20 : SchedWriteRes<[UnitIssue]> {
    let Latency = 20;
    let ReleaseAtCycles = [20];
  }

  def : InstRW<[Lat2], (instregex "^MOV[BWL]_L")>;
  def : InstRW<[Lat2], (instrs MOVi32, MULL, MULSW, MULUW, DMULS, DMULU)>;
  def : InstRW<[Lat14], (instrs DIVU, DIVS)>;
  def : InstRW<[Lat20], (instrs FPU1, FPU2, FPU3)>;
}
