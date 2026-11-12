## AI Usage
I used AI to help understand the assignment, brainstorming  design decisions, and writing unit tests.

# RUBRIC.5.md — Part V Rubric Defense
## Files submitted

- `execute.cpp` — new, the ALU and the execute stage
- `pipeline.cpp` — new, owns the five stages and handles stalls and redirects
- `memory_stage.cpp` — new, a placeholder until Part 6
- `writeback_stage.cpp` — new, a placeholder until Part 7
- `fetch.cpp` — changed, predicts branches and can be frozen
- `decode.cpp` — changed, detects the load-use hazard, and fixed to cover
  all the instruction variants Dr. Marz said were required
- `instruction.cpp` — changed, added a `predicted_taken` field
- `main.cpp` — changed, runs the pipeline

Everything else is the same as Parts 1 through 4.

Build: `g++ -std=c++17 -Wall -Wextra -Werror -o vm main.cpp`
Run: `./vm -i stdio.elf`

Running it on `stdio.elf` walks through the start code. The branch at
0x2510 (`bge t0, t1`) gets t1 forwarded from the EX/MEM latch, comes out
not taken, and costs no bubble since the predictor guessed right. t0 was
set three instructions earlier, so it is past both forwarding latches and
comes from the register file. Writeback is still a placeholder, so that
read gives 0 for now.

## Category A — Build and Structure (0.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| A1 | Compiles cleanly, execute stage in its own file, no external dependencies. | -0.0 |
| A2 | Compiles but emits warnings that indicate real problems (e.g., truncation, signedness on the ALU operands, undefined shift amounts). | -0.25 |
| A3 | Compiles only after trivial fixes (missing include/import, one typo), OR execute is not separated into its own file. | -0.5 |
| A4 | Does not compile; requires nontrivial edits to build. | -0.5 |

**Self-assessment: A1, no deduction.**

relevant file: execute.cpp

Only `main.cpp` goes to the compiler and it builds clean with `-Werror`
on. I checked this on tesla19 too.

`execute.cpp` has the ALU and the execute stage. No shift is ever done by
an amount that could be 32 or more, and the two divide cases C++ leaves
undefined are handled before the division happens, so there is nothing for
the sanitizers to find either. I ran everything under
`-fsanitize=undefined` and it came back clean.

## Category B — Core ALU Operations (5.0 pts)

| Step | Criterion | Deduction |
|---|---|---|
| B1 | Every `AluOp` computes the correct 32-bit `result`: Add/Sub/Mul; the signed/unsigned splits (Div/DivU, Rem/RemU) with defined behavior on divide-by-zero and signed overflow; the shift splits (LeftShift, RightShiftA arithmetic, RightShiftL logical) with the shift amount masked to 5 bits; Or/Xor/And; Slt/SltU. Reads the `left`/`right` inputs populated by decode. | -0.0 |
| B2 | Mostly correct, but a minor issue: one signed/unsigned pair swapped (e.g., SRA computed as SRL, or DIVU as DIV), OR shift amount not masked to 5 bits (undefined behavior for shifts ≥ 32). | -1.5 |
| B3 | Divide-by-zero or signed-overflow (`INT_MIN / -1`) not handled to the RISC-V defined result, OR one arithmetic group (e.g., all shifts, or Mul) systematically wrong. | -2.5 |
| B4 | Two or more operation groups wrong, OR the ALU inspects the instruction/opcode instead of dispatching purely on `aluop`. | -3.5 |
| B5 | ALU does not meaningfully compute results from `aluop`. | -4.5 |

**Self-assessment: B1, no deduction.**

relevant file: execute.cpp, `alu_execute` on line 170

### Dispatching on aluop

`alu_execute` (line 170) picks the operation from the `aluop` field decode
set and nothing else. It reads `left` and `right` as decode filled them in.

funct3 is read in two places, but only to pick between instructions that
share an aluop. MUL, MULH, MULHSU, and MULHU all come in as `ALU_MUL`, and
SLT and SLTU both come in as `ALU_SUB`. Dr. Marz said this is how those
variants are meant to work, since the ALU table only has the thirteen
operations.

### Shifts

All three shifts mask their amount to five bits (line 37), so a shift of
32 or more is a shift of 0 rather than undefined behavior.

The arithmetic right shift (line 156) does not use a signed shift, since
that is implementation defined in C++. It shifts logically and then sign
extends from where the original sign bit ended up, using the
`sign_extend` from Part 1.

### Divide and remainder

The four functions on lines 96 through 153 handle the cases RISC-V defines
and C++ does not:

| | DIV | DIVU | REM | REMU |
|---|---|---|---|---|
| divisor is 0 | all ones | all ones | the dividend | the dividend |
| most negative / -1 | the dividend | n/a | 0 | n/a |

That second row matters for more than correctness. In C++, `INT_MIN / -1`
is undefined and crashes on x86, so the check has to happen before the
division runs.

### Multiply

MUL keeps the low 32 bits. The three high multiplies go through
`multiply_high` (line 80), which casts each operand to 64 bits as signed
or unsigned depending on which variant it is, then keeps the top half.

## Category C — NZCV Flags and Comparison/Branch Conditions (4.0 pts)

| Step | Criterion | Deduction |
|---|---|---|
| C1 | N/Z/C/V computed from a single wide (≥33-bit) add, with Sub as `a + ~b + 1`; carry convention correct (`C == 1` means no borrow, i.e., `a ≥ b` unsigned); SLT/SLTU produce the correct set result; all six branch conditions (EQ/NE via Z, LT/GE via N≠V, LTU/GEU via C) resolve correctly, including at the `0xFFFFFFFF` unsigned boundary. | -0.0 |
| C2 | Flags and conditions correct, but a minor issue: SLT/SLTU result placed in the wrong bit, OR one flag computed correctly but by an ad-hoc path rather than the shared wide-add (fragile but works on the test set). | -1.5 |
| C3 | The carry/borrow convention is inverted, so all unsigned comparisons (BLTU/BGEU/SLTU) are backwards, OR the signed overflow flag (V) is wrong so signed branches (BLT/BGE) fail on overflow cases. | -2.5 |
| C4 | Branch/comparison conditions not derived from the SUB result/flags (e.g., separate hand-written comparisons that disagree with the flags), OR two or more conditions systematically wrong. | -3.0 |
| C5 | NZCV flags and comparison conditions not meaningfully produced. | -3.5 |

**Self-assessment: C1, no deduction.**

relevant file: execute.cpp, `wide_add` on line 44

### One wide add

Every add and subtract goes through `wide_add` (line 44), which does the
arithmetic in a 64-bit accumulator so the carry out of bit 31 survives.
Subtraction is `a + ~b + 1`. All four flags are read off that one result
(lines 60 through 72), so there is no second path any of them could
disagree with.

### The carry convention

C is the carry out of bit 31, which for a subtraction means **no borrow**.
So `C == 1` is `a >= b` unsigned. I picked that convention once and
nothing inverts it anywhere.

The tests check it at the boundary that would catch an inversion:
`0xFFFFFFFF - 1` does not borrow, and `1 - 0xFFFFFFFF` does.

### Overflow

V uses a different formula for add and subtract (lines 72 and 68). An add
overflows when both operands have the same sign and the result does not.
A subtract overflows when they have different signs and the result takes
the wrong one.

### Branch conditions

`branch_condition` (line 492) turns funct3 into a flag test:

| instruction | condition |
|---|---|
| BEQ | Z |
| BNE | not Z |
| BLT | N != V |
| BGE | N == V |
| BLTU | C == 0 |
| BGEU | C == 1 |

Nothing compares the operands a second time. The subtraction the ALU
already did set the flags, and every condition reads those.

### SLT and SLTU

Both come into the ALU as `ALU_SUB`. The subtraction runs, the flags get
set, and then the condition bit becomes the result instead of the
difference (lines 188 through 200): `N != V` for SLT and `C == 0` for SLTU, in bit 0.

A plain SUB has funct3 of zero, so it falls through and gives back the
difference as usual.

## Category D — Load/Store Address Calculation (3.0 pts)

| Step | Criterion | Deduction |
|---|---|---|
| D1 | LOAD/STORE force the ALU to ADD (`left` = base register, `right` = sign-extended offset); the ALU does **not** inspect the instruction to decide this; the computed address lands in `result` for the memory stage; `strval` is left intact for stores. | -0.0 |

**Self-assessment: D1, no deduction.**

relevant files: decode.cpp, `aluop_of` on line 580; execute.cpp

Decode forces both loads and stores to `ALU_ADD` (decode.cpp line 586)
regardless of funct3, since there funct3 is the access size rather than an
operation. By the time the instruction reaches the ALU it is an ordinary
add, so the ALU never has to know what it is working on.

`left` is the base register and `right` is the sign-extended offset, both
filled in by decode. The sum lands in `result` for the memory stage to use.

A store keeps its value in the `disp` field, which the ALU never touches,
so it arrives at the memory stage unchanged.

## Category E — Operand Forwarding (3.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| E1 | Forwards from both the EX/MEM latch and the MEM/WB latch into each ALU source; nearer source (EX/MEM) takes priority; only forwards when the producer writes a register and its `rd != 0`; reads the stable "current" latches on the rising edge (no read of a "next" buffer another stage is writing). | -0.0 |
| E2 | Forwarding works, but a minor issue: priority between the two forward sources not enforced (stale value can win when both match), OR x0 not excluded so a spurious forward from `rd == 0` can occur. | -0.75 |
| E3 | Only one forwarding path implemented (EX/MEM **or** MEM/WB but not both), so a class of two-instruction-distance hazards reads stale register values. | -1.5 |
| E4 | Forwarding reads a value that is not yet stable (reaches into a "next" buffer / wrong phase), introducing a race, OR forwards without checking that the producer actually writes a register. | -2.25 |
| E5 | No operand forwarding; dependent instructions consume stale register-file values. | -3.0 |

**Self-assessment: E1, no deduction.**

relevant file: execute.cpp, `forward` on line 429

### Both paths, nearer first

`forward` (line 429) checks the EX/MEM latch first and the MEM/WB latch
second, and returns on the first match. So when both hold a value for the
same register, the nearer one wins, since it is the more recent producer.

### Only real producers

`writes_a_register` (line 300) is what decides whether a latch holds
something worth forwarding. An instruction with `rd` of 0 writes nothing,
and branches and stores write nothing regardless. `forward` also returns
early when the source register is x0, since x0 is always zero.

Forwarding only happens for sources the instruction actually reads.
`reads_rs1` and `reads_rs2` (lines 276 and 291) keep a U type or J type from
forwarding against immediate bits that happen to sit where a register
number would be.

A store's value, and an atomic's, lives in `disp` rather than `right`, so
that is the field that gets the forwarded value for those (line 368).

### Reading stable latches

`forward` is only called from `rising`, and it reads through
`PipelineLatch::read`, which always returns the `current` copy. The `next`
copy is not reachable from outside the latch at all, so there is no way to
read a value another stage is partway through writing.

## Category F — Stalling and the Load-Use Hazard (2.0 pts)

| Step | Criterion | Deduction |
|---|---|---|
| F1 | Detects when the instruction in execute is a LOAD whose `rd` matches an `rs1`/`rs2` of the instruction in decode; stalls exactly one cycle (freeze PC and the fetch/decode latch, inject one bubble); then forwards from the MEM/WB latch on the following cycle so the load value is delivered. | -0.0 |

**Self-assessment: F1, no deduction.**

relevant files: decode.cpp, `check_load_use` on line 826; pipeline.cpp

### Detection

`check_load_use` (decode.cpp line 826) looks at the ID/EX latch for a load
whose `rd` is one of this instruction's sources. It checks `memop` to tell
a load from a store, skips a `rd` of 0, and skips instructions that read no
registers.

### Stalling

`Pipeline::falling_edge_stalled` (pipeline.cpp line 196) does three things:

- fetch does not write its latch and does not move the PC, so decode sees
  the same instruction next clock
- decode writes a NOP into the ID/EX latch instead of what it decoded
- everything downstream carries on, so the pipeline keeps draining

The stall lasts one clock. On the next one the load has moved to the
memory stage, so the MEM/WB forwarding path covers it.

## Category G — Branch Resolution in Execute (2.0 pts)

| Step | Criterion | Deduction |
|---|---|---|
| G1 | Computes taken/not-taken (from the NZCV flags for branches, forced taken for JAL/JALR) and the actual target; compares both against the fetch prediction; on a misprediction squashes the instructions in IF and ID (bubbles), redirects the PC to the correct target, and updates the branch predictor with the real outcome; correct prediction incurs no bubble. | -0.0 |

**Self-assessment: G1, no deduction.**

relevant files: execute.cpp, `resolve_branch` on line 457; pipeline.cpp,
`check_misprediction` on line 127

### Working out what happened

`resolve_branch` (execute.cpp line 457) sets whether the instruction
redirects and where to. A branch asks the flags, and JAL and JALR always
go. A JALR target is rs1 plus the immediate with the low bit cleared,
since an instruction address is always even.

### Comparing against the guess

Fetch records what it guessed in the `predicted_taken` field, which rides
along with the instruction. `check_misprediction` (pipeline.cpp line 127)
compares that against what actually happened:

- predicted taken and taken: nothing to do, fetch already went there
- predicted not taken and not taken: nothing to do
- predicted not taken but taken: redirect to the target
- predicted taken but not taken: redirect to the next instruction
- JALR: always redirect, since fetch cannot know a register value

### Squashing

`falling_edge_squashed` (pipeline.cpp line 208) writes a NOP into both the
IF/ID and ID/EX latches, so the two instructions from the wrong path never
run, then sets the PC to the real target.

### Updating the predictor

`update_predictor` (pipeline.cpp line 222) runs on every branch, not just
the mispredicted ones, so a correct guess still reinforces the history.
Jumps are skipped since there is nothing to learn from one.

### A correct guess costs nothing

A branch whose guess was right returns false from `check_misprediction`,
so no bubbles are written and the PC is left alone. Running on `stdio.elf`
shows this: the branch at 0x2510 is predicted not taken, comes out not
taken, and the clock is not marked as squashed.