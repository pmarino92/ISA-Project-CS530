# RUBRIC.3.md — Part III Rubric Defense

## Files submitted

- `instruction.cpp` — new, the pipeline instruction struct and the latch
- `branch_predictor.cpp` — new, the branch target buffer
- `fetch.cpp` — new, the fetch stage
- `main.cpp` — changed, runs fetch for a few clocks so the stage can be seen working, to help with grading

Everything else is the same as Parts 1 and 2.

Build: `g++ -std=c++17 -Wall -Wextra -Werror -o vm main.cpp`
Run: `./vm -i stdio.elf`

When I run it on `stdio.elf` it fetches real instructions starting at the
entry point 0x24f0. The first two are `auipc sp, 0xfe` and
`addi sp, sp, -1264`, which is the start code setting up the stack pointer.

## Category A — Build and Structure (0.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| A1 | Compiles cleanly, fetch stage in its own file, no external dependencies. | -0.0 |
| A2 | Compiles but emits warnings that indicate real problems (e.g., truncation, signedness, unaligned reads on the instruction word). | -0.25 |
| A3 | Compiles only after trivial fixes (missing include/import, one typo), OR fetch is not separated into its own file. | -0.5 |
| A4 | Does not compile; requires nontrivial edits to build. | -0.5 |

**Self-assessment: A1, no deduction.**

relevant file: fetch.cpp

Only `main.cpp` goes to the compiler, same as my earlier parts, and it
builds clean with `-Werror` on. I checked this on tesla19 too, not just my
laptop.

`fetch.cpp` has the fetch stage and nothing else. It includes
`branch_predictor.cpp`, `instruction.cpp`, and `machine.cpp` (lines 14-16)
because the stage needs a predictor, a latch to write to, and a HART to
fetch for. Standard library otherwise.

## Category B — Instruction Fetch and Little-Endian Assembly (3.0 pts)

| Step | Criterion | Deduction |
|---|---|---|
| B1 | Reads exactly 4 bytes at the PC; assembles them little-endian into the 32-bit `inst`; advances PC by 4 (except where redirected by a branch/jump); starts from `e_entry`. | -0.0 |
| B2 | Fetch works, but a minor issue: PC advance handled awkwardly (e.g., advanced in the wrong phase) or fetch does not cleanly start from `e_entry`. | -0.5 |
| B3 | Byte assembly is host-endian rather than explicitly little-endian (works only on little-endian hosts), OR the 4-byte read is not bounds-checked against RAM. | -0.75 |
| B4 | Instruction word assembled at wrong byte order/offsets so the fetched value is systematically wrong, OR PC not advanced. | -1.0 |
| B5 | Instruction not fetched from memory at the PC. | -1.5 |

**Self-assessment: B1, no deduction.**

relevant file: fetch.cpp, `rising` on line 37 and `falling` on line 56

### Reads exactly 4 bytes at the PC

`rising` grabs the PC from the HART and asks memory for four bytes at that
address (line 43). `INSTRUCTION_BYTES` is 4 (line 21) since every RV32IMA
instruction is that size.

### Assembled little-endian

The read goes through `RAM::read` from Part 1, which shifts each byte into
place with the byte at the address being the least significant one.

### Bounds-checked

`RAM::read` turns away an address that would run past the end of memory, and
does the math in 64 bits so an address near the top can't wrap and look
valid. If the read gets refused I leave a NOP in place of the instruction
and set a fault flag (lines 43-48) instead of using garbage.

### Advances the PC by 4

`falling` calls `advance_program_counter` (line 63), which adds 4. That
happens on the falling edge and not the rising one, so the PC the rising
edge reads is the one the instruction actually came from. A branch or jump
redirects by setting the PC outright, and the next fetch picks up from
wherever it got put.

### Starts from e_entry

`main.cpp` sets every HART's PC to the ELF entry point after loading, so the
first fetch comes from there. On `stdio.elf` that's 0x24f0, which is what
`viewelf` reports.

## Category C — Pipeline Instruction Structure (2.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| C1 | Structure defined with all specified fields (`inst`, `left`, `right`, `result`, `disp`/`strval`, `rd`, `memop`, `aluop`) at correct sizes; `inst` populated by fetch; structure is what gets handed between stages. | -0.0 |
| C2 | Structure present and used, but one or two fields missing/mis-sized, OR fetch populates fields it should not yet touch. | -0.5 |
| C3 | Structure exists but is not the vehicle passed between stages (e.g., fetch writes loose variables instead), so later parts cannot build on it. | -1.0 |
| C4 | No usable pipeline instruction structure. | -2.0 |

**Self-assessment: C1, no deduction.**

relevant file: instruction.cpp, `struct Instruction` on line 55

### All fields at the right sizes

Lines 57-64, matching the table in the writeup:

| field | type | size |
|---|---|---|
| `inst` | `uint32_t` | 4 |
| `left` | `uint32_t` | 4 |
| `right` | `uint32_t` | 4 |
| `result` | `uint32_t` | 4 |
| `disp` | `uint32_t` | 4 |
| `rd` | `uint8_t` | 1 |
| `memop` | `uint8_t` | 1 |
| `aluop` | `uint8_t` | 1 |

`disp` is the field with two names in the table, since it holds a
displacement for branches and jumps or the value a store writes.

`aluop` holds a value from `AluOp` (line 17), which has the thirteen
operations from the writeup and nothing else. `memop` uses the constants on
lines 39-46: bit 2 picks load or store and the low two bits pick the size,
so a word load is 0b011 and a byte store is 0b101.

### inst populated by fetch, and nothing else

`falling` makes an `Instruction` and sets only `inst` (lines 58-59). The
other fields keep whatever the constructor gave them (line 66), since there
aren't any later stages yet to fill them in.

### The structure is what gets handed between stages

`PipelineLatch` (line 87) is the register between two stages and it holds
two copies of the instruction. A stage reads the current one (line 97) on
the rising edge and writes the next one (line 103) on the falling edge, so
two stages never touch the same copy in the same phase. `swap` (line 109)
makes the written copy visible at the end of the clock. That's the double
buffering from the multithreading section, so once the stages are threaded
the barrier should handle the mutual exclusion on its own.

## Category D — Branch Predictor Table (3.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| D1 | Table keyed on branch PC with `-bp` rows; 2-bit state per entry; a PC not in the table predicts the `-bpD` default; `-bp 0` disables prediction. | -0.0 |
| D2 | Predictor works, but a minor issue: `-bpD` default not honored (hardcoded to strongly-not-taken), OR `-bp 0` not handled as "disabled." | -0.5 |
| D3 | Table present but keyed/indexed incorrectly (e.g., wrong PC bits, collisions not handled as spec requires), OR only 1 bit of state kept. | -1.5 |
| D4 | Predictor table located or updated incorrectly so predictions are not meaningfully tied to the branch PC. | -2.5 |
| D5 | No branch predictor table. | -3.5 |

**Self-assessment: D1, no deduction.**

relevant file: branch_predictor.cpp

### Keyed on the branch PC with -bp rows

The table gets sized by `-bp` in the constructor (line 18), and each row
holds the branch's PC along with its history (line 79).

`row_for` (line 106) picks the row. Instructions are four bytes apart, so
the bottom two bits of an instruction address are always zero and using them
would leave three quarters of the table empty. Dropping them first spreads
branches across the rows. I used modulo instead of a mask since `-bp` can be
any number, not just a power of two.

A lookup only counts as a hit if the row holds that exact PC (line 45), so a
prediction is always tied to the branch it came from.

### 2-bit state per entry

`history` gets masked by `HISTORY_MASK` (line 77) everywhere it's written,
so the value stays between 0 and 3.

### A PC not in the table predicts the -bpD default

`initial` comes from `-bpD` in the constructor (line 18), masked to two bits.
`predict` returns it for any PC the table doesn't have (lines 45-48). It's
not hardcoded, so all four values work.

### Collisions

If a row holds a different branch, that entry gets replaced with the new PC
and the default history (lines 65-70), and then the outcome shifts in on top
of that. The branch that lost the row goes back to the default next time
it's looked up. This is what Daniel said to do on Discord.

### -bp 0 disables prediction

A table with no rows is disabled (line 25). `predict` returns the default
without touching the table and `update` does nothing (lines 39, 59).

## Category E — Shift-Register Implementation (0.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| E1 | The 2-bit state is updated as a shift-left register (outcome shifted in); contains no `if`/`switch` ladder enumerating the four states. | -0.0 |
| E2 | Predictor produces correct state transitions, but is implemented with an `if`/`switch` state machine instead of a shift register (violates the restriction). | -0.5 |
| E3 | Neither a shift register nor a correct state machine (transitions wrong). | -0.5 |

**Self-assessment: E1, no deduction.**

relevant file: branch_predictor.cpp, `shift_in` on line 99

The whole update is one line:

```cpp
return static_cast<uint8_t>(((history << 1) | outcome) & HISTORY_MASK);
```

The history shifts left, the outcome goes into the low bit, and the mask
throws out the bit that falls off the top. There's no `if`, `else`, ternary,
or `switch` anywhere in the function. The outcome comes from casting the
`bool` straight to a `uint8_t` (line 101), which gives 1 or 0 without
branching.

The two bits end up being the last two outcomes with the most recent one in
the low bit. Four taken branches in a row leave it at 11, and two not-taken
clear it back to 00.