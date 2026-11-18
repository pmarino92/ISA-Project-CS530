## AI Usage
I used AI to help understand the assignment, brainstorming  design decisions, and writing unit tests.

# RUBRIC.6.md — Part VI Rubric Defense

Build: `g++ -std=c++17 -Wall -Wextra -Werror -o vm main.cpp`
Run: `./vm -i stdio.elf`


## Category A — Build and Structure (0.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| A1 | Compiles cleanly, memory stage in its own file, no external dependencies. | -0.0 |
| A2 | Compiles but emits warnings that indicate real problems (e.g., truncation, signedness on sub-word loads, unaligned access on the memory word). | -0.25 |
| A3 | Compiles only after trivial fixes (missing include/import, one typo), OR memory is not separated into its own file. | -0.5 |
| A4 | Does not compile; requires nontrivial edits to build. | -0.5 |

**Self-assessment: A1, no deduction.**

relevant file: memory_stage.cpp

Only `main.cpp` goes to the compiler and it builds clean with `-Werror`
on. I checked this on tesla19 too.

The memory stage is in `memory_stage.cpp` and nothing else is. The cache,
the MMU, the coherency bus, and the seam are each in their own file as
well, since they are separate pieces that the memory stage uses rather
than part of it.

Every byte that moves is handled a byte at a time with shifts and masks,
so there are no unaligned or type-punned reads to warn about. I ran
everything under `-fsanitize=undefined` (`make asan`) and it came back
clean.

## Category B — Load/Store Execution and Sub-Word Extension (3.0 pts)

| Step | Criterion | Deduction |
|---|---|---|
| B1 | STORE writes `strval` to the address in `result` (SB/SH/SW at 1/2/4 bytes, little-endian); LOAD reads from `result` and **overwrites** `result` with the loaded value; LB/LH sign-extend via the Part I `sign_extend`, LBU/LHU zero-extended; non-memory instructions pass through untouched. | -0.0 |
| B2 | Correct, but a minor issue: LOAD result written to a field other than `result` (later parts tolerate it), OR SW/LW correct but a sub-word width read/writes one extra/fewer byte in a way the test set tolerates. | -0.5 |
| B3 | One extension error: LB/LH zero-extend instead of sign-extend (or LBU/LHU sign-extend), OR sub-word access not little-endian. | -1.0 |
| B4 | Load/store not sized by the memop width (always 32-bit), OR STORE uses the wrong value/address, OR LOAD does not overwrite `result` for the writeback stage. | -2.0 |
| B5 | Load/store data not moved to/from memory in a usable way. | -3.0 |

**Self-assessment: B1, no deduction.**

relevant file: memory_stage.cpp, `rising` on line 31

### Only three kinds of instruction do anything

`rising` (line 31) checks the opcode and the memop field. An atomic goes
to `run_atomic` (line 52), a store to `run_store` (line 69), a load to
`run_load` (line 75), and anything with no memop is left exactly as it
arrived (line 64). A NOP coming through as a
bubble touches nothing.

### Stores

`run_store` (line 178) writes the store value to the address the ALU
left in `result` (line 183), at the width `memop` says (`access_width`,
line 125). The store value is what the writeup calls `strval`. My
decode stage puts rs2 in the `disp` field for a store, since a store has
no displacement of its own (instruction.cpp line 62). The width comes
from the low two bits of memop, which is the size the decode stage put
there.

A byte store only writes one byte and a halfword only two, so the rest of
the word in memory is left alone. The tests check that against a marker
written beforehand.

### Loads

`run_load` (line 196) reads at the same width and then overwrites `result`
with what it found (line 211). The address is gone from `result` after that, since
writeback is what puts the value in a register and it reads `result` to
do it.

### Sign and zero extension

`extend` (line 237) looks at funct3 rather than memop, since memop throws
away the difference between LB and LBU. A signed form goes through the
Part 1 `sign_extend` from bit 7 for a byte or bit 15 for a halfword, and
an unsigned form is already correct with zeros above it.

A word load needs neither, since there is nothing above it.

### Little endian

The RAM layer from Part 1 is what assembles bytes into a value, and it
puts the byte at the address in the least significant position. The cache
does the same when it puts a value together from a line's bytes
(cache.cpp line 144), and takes it apart the same way on a write.

## Category C — Cache Hierarchy and Lookup (3.0 pts)

| Step | Criterion | Deduction |
|---|---|---|
| C1 | Access probes L1, then L2, then L3 on a miss, then main memory; each level indexed/tagged by its own block size (`-cbs`, a power of two); `-cL` honored (`0` = no cache, `1`/`2`/`3` = levels present); a lower-level hit fills the higher levels; hit/miss determined by a valid tag match. | -0.0 |
| C2 | Lookup works, but a minor issue: a lower-level hit does not refill the higher level(s) (correct data, wrong locality), OR `-cL 0` path still routes through a cache structure that always misses rather than bypassing. | -0.5 |
| C3 | One level mis-indexed (wrong block-offset/index split for its `-cbs`), OR the hierarchy is probed in the wrong order so a stale higher-level copy can shadow a fresher lower-level one. | -1.5 |
| C4 | Only a single flat cache implemented regardless of `-cL`, OR hit/miss determined by something other than a valid tag match. | -2.25 |
| C5 | No usable cache lookup; every access goes straight to memory (with caches configured on). | -3.0 |

**Self-assessment: C1, no deduction.**

relevant files: cache.cpp, `find_or_fill` on line 499; machine.cpp, the
HART constructor on line 45

### One class, three instances

`Cache` is one class configured three ways. Each level holds its own
`CacheConfig`, so its block size, associativity, write policy, and
eviction policy are its own.

Each level has a pointer to the one below it. A miss calls `read_below`
(line 630), which asks that level, and the lowest level goes to memory
instead. The whole block comes up in one access to the level below
(line 528), so the level below counts a fill as one use rather than one
per byte. So a lookup walks L1 to L2 to L3 to memory without any level
knowing how deep the stack is.

### Indexed by its own block size

`set_of` and `tag_of` (lines 442 and 447) both divide by this level's block
size before doing anything else, so the offset, index, and tag split is
per level. Two levels with different block sizes index the same address
differently, which is what they are supposed to do.

An access that runs past the end of a line (a word at an odd address, or
any word with a block smaller than four bytes) is split at the line
boundary by `read_bytes` and `write_bytes` (lines 175 and 208). Each
piece goes through its own line, so nothing goes around the cache to
memory and a dirty line is never skipped.

### A lower hit fills the higher levels

This falls out of the recursion. When L1 misses it calls L2's `read`,
which is the same function and keeps the line itself. So a line found in
L3 ends up in L2 and L1 on the way back up (line 528), and the tests check
that both levels hold it afterward.

### -cL honored

The HART constructor (machine.cpp line 45) builds levels from the bottom
up and only builds as many as `-cL` asks for (lines 63 and 69). With `-cL 0` no cache
objects exist at all, and the seam goes straight to memory (memory_seam.cpp
line 60) rather than through something that always misses.

Level 3 is built by the machine rather than a HART (machine.cpp line 214),
since it is shared.

### Hit by valid tag match

`find` (line 461) walks the ways of a set and matches on the tag, skipping
any line whose state is invalid (line 470). Nothing else decides a hit.

## Category D — Associativity and Eviction Policies (2.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| D1 | Direct-mapped, set-associative, and fully-associative mappings all correct per level; on a miss into a full set the victim is chosen by the level's configured policy (FIFO/LRU/LFU); the chosen policy's bookkeeping (insertion order / recency / frequency) is updated on the right events. | -0.0 |
| D2 | Associativity correct, but a minor issue: one policy's bookkeeping updated on the wrong event (e.g., LRU updated only on miss, not on hit), producing occasional wrong victims. | -0.5 |
| D3 | One eviction policy systematically wrong (e.g., LFU behaves as FIFO), OR set-associative/fully-associative collapses to a single way. | -1.25 |
| D4 | Associativity not honored (all levels treated as direct-mapped regardless of `dm`/`sa`/`fa`), OR victim chosen arbitrarily rather than by the configured policy. | -1.75 |
| D5 | No meaningful associativity or eviction; entries overwritten without a set/policy model. | -2.5 |

**Self-assessment: D1, no deduction.**

relevant file: cache.cpp, `ways_for` on line 426 and `choose_victim` on
line 551

### The three mappings

`ways_for` (line 426) turns the level's type into a number of ways:

- direct mapped is one way, so every address has exactly one place to go
- set associative is `1 << ways_exponent` ways, from the number after the
  comma in `sa,<exp>`
- fully associative puts every line in one set, so a line can go anywhere

The set count falls out of that: total lines divided by ways (line 99). A direct
mapped cache gets one set per line and a fully associative one gets a
single set holding all of them.

The tests check this both ways. Two addresses that collide in a direct
mapped cache push each other out, and the same two both fit in a set
associative one.

### Choosing a victim

`choose_victim` (line 551) takes an empty way whenever there is one, since
there is nothing to throw out. Otherwise it walks the set comparing on
whichever field the policy uses:

- **FIFO** compares `inserted`, set when the line is filled and never
  touched again, so the oldest arrival loses
- **LRU** compares `last_used`, bumped on every access
- **LFU** compares `use_count`, also bumped on every access

### Bookkeeping updated on the right event

`touch` (line 453) runs on every read and every write, hit or miss, so
recency and frequency both count accesses rather than fills. `inserted`
is set only in `fill` (line 543), which is what separates FIFO from LRU.

The tests tell the three apart with the same access pattern: fill two
ways, use the older line again, then force an eviction. FIFO throws out
the one that was used again, LRU and LFU keep it.

A level below only counts real accesses. A fill from the level above is
one use of the line, not one per byte, so LFU at level 2 is not skewed
by how big level 1's blocks are. A test checks that a line filled once
loses to one read three times.

## Category E — Write Policies (2.0 pts)

| Step | Criterion | Deduction |
|---|---|---|
| E1 | `wt` writes propagate to the next level (and ultimately memory) on every store; `wb` marks the line dirty and defers the write, flushing to the next level only on eviction of a dirty line; dirty bits tracked per line; the `-cw` setting honored per level. | -0.0 |
| E2 | Policy correct, but a minor issue: a dirty line is flushed on eviction even when clean (redundant writes, correct data), OR write-allocate/no-write-allocate choice inconsistent but not data-corrupting. | -0.5 |
| E3 | Write-back does not flush dirty lines on eviction (silently loses stores), OR write-through does not propagate past the first level. | -1.0 |
| E4 | Write policy not distinguished (`wt` and `wb` behave identically), OR dirty state not tracked at all. | -2.0 |

**Self-assessment: E1, no deduction.**

relevant file: cache.cpp, `write_bytes` on line 208 and `evict` on line 598

### Write through

`write_bytes` (line 208, which `write` on line 152 calls) puts the bytes
in the line, and on a write through level (line 236) calls `write_below`
(line 245), so the store goes to the next level immediately. With every level writing
through, a store reaches memory in the same access.

### Write back

The same function marks the line modified instead (line 254) and stops
there. Memory does not see the store until the line is evicted.

A write through line is left exclusive rather than modified (line 241),
since the level below already has the bytes. That keeps it clean, so
evicting it later never writes the same bytes down a second time.

Each level reads its own `-cW` setting, so a machine can write through at
level 1 and back at level 3. The tests check that a write-back level in
the middle stops a store that a write-through level above it passed down.

### Dirty tracked per line

A line's dirty state is part of its MESI state rather than a separate
flag. `dirty()` (line 64) is true only for a modified line, which is the
same thing: modified means written to and memory does not have it yet.

### Flushed on eviction, and only when dirty

`evict` (line 598) checks `dirty()` before doing anything (line 600). A clean line is
just marked invalid, and a modified one goes through `flush` (line 616)
first so its bytes are not lost.

The tests check both directions. A dirty line's value turns up in memory
after it is pushed out, and a clean line's eviction leaves memory alone
even when memory was changed behind the cache's back.

### Write allocate

A write that misses pulls the line in first (line 220), the same way a read
does. That keeps write-back correct, since a partially written line would
otherwise flush bytes that were never read in.

## Category F — Cache Coherency (MESI) (3.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| F1 | Lines carry Modified/Exclusive/Shared/Invalid state; a read miss that finds the line in another cache lands in Shared (with the holder demoted from M/E as required, writing back if Modified); a write/RFO invalidates other copies and moves the writer to Modified; snoops serialize on a single bus point so at most one transaction is in flight; `-cc none` disables coherency and `-cc dir` uses a directory instead of a global snoop bus. | -0.0 |
| F2 | Transitions correct, but a minor issue: Exclusive not distinguished from Shared (a clean exclusive line always treated as Shared, causing extra bus traffic but no incorrect data), OR write-back on an M→S downgrade issued redundantly. | -0.75 |
| F3 | One transition class wrong: a write does not invalidate other sharers (stale reads possible on another HART), OR an M line is not written back when another HART reads it. | -1.75 |
| F4 | Snoops not serialized (no single bus/serialization point), so concurrent transactions can race, OR two or more state transitions systematically wrong. | -2.5 |
| F5 | No coherency protocol; per-HART caches can hold conflicting values with no reconciliation. | -3.5 |

**Self-assessment: F1, no deduction.**

relevant files: cache.cpp, `LineState` on line 28; coherency.cpp,
`read_request` on line 74 and `write_request` on line 109

### Four states

Every line carries one of Invalid, Shared, Exclusive, or Modified
(cache.cpp line 28) instead of the valid and dirty flags it had before.
Invalid is a line holding nothing, Shared and Exclusive are both clean
and differ only in whether anybody else has it, and Modified means
written to.

### A read miss

The seam asks the bus before filling a line it does not have
(memory_seam.cpp line 78). `read_request` (coherency.cpp line 74) goes to
every other HART and downgrades anyone holding it (line 94).

Only level 1 signs up with the bus, but a snoop does not stop there. It
carries on into that HART's private level 2 (cache.cpp lines 308 and
335) and stops above the shared level 3, which every HART reaches anyway
(machine.cpp line 217). Without that, a HART whose level 1 copy was
invalidated could miss into its own level 2 and get the old bytes back.
A test with two levels per HART checks exactly that.

`snoop_downgrade` (cache.cpp line 308) writes a modified line back before
dropping it to shared, since the reader needs the newer bytes. Level 1 goes first and level 2
after it, so a modified line written back into level 2 is pushed on past
it to where the reader can see it. A line that
was exclusive or shared just becomes shared with nothing written.

The bus reports whether anybody had it. If somebody did, the reader's line
is set to shared (memory_seam.cpp line 93); if nobody did, the fill left it
exclusive (cache.cpp line 540) and it stays that way.

### A write

`write_request` (coherency.cpp line 109) invalidates every other copy
before the write lands. `snoop_invalidate` (cache.cpp line 335) writes a
modified line back first so its bytes are not lost, then marks the line
invalid.

The fill for a write starts the line modified (cache.cpp line 540), so the
writer ends up holding the only valid copy. A write through level then
holds it exclusive instead (line 241), which is the same thing for a
line memory already agrees with.

The tests check the thing F3 is about: one HART reads a value, another
writes a new one, and the first HART reading again gets the new value
rather than the copy it was holding.

### Serialization

Every transaction goes through the one `CoherencyBus` the machine owns
(machine.cpp line 271), and the bus holds one mutex (coherency.cpp line
185). The seam takes it at the start of every read and write
(memory_seam.cpp lines 48, 102, and 156) and keeps it until the access
is done, so the translation, the snoops, and the cache access are one
transaction and at most one is ever in flight.

The bus being the only way a cache talks to another cache is what makes
that one lock enough. Part 7 is where the stages run in threads, and
nothing about this has to change for that.

### none and dir

`enabled()` (coherency.cpp line 45) is false for `-cC none`, and both
request functions return without doing anything. The tests check that two
HARTs then keep conflicting copies, which is what turning coherency off
means.

With `-cC snoop` a request is broadcast to every other HART. With
`-cC dir` the bus keeps a directory instead: a map from each line to the
HARTs that have asked for it. `targets_for` (coherency.cpp line 208)
sends a request only to the HARTs the directory lists. A read adds the
reader (line 99), and a write leaves only the writer (line 133).

A directory line covers the widest private block (line 189), so one
entry covers everything a snoop at that address can touch. An entry is
never trimmed when a cache evicts quietly. That can only cost a snoop
that finds nothing, never miss a HART that does hold the line.

The transitions are the same either way, and the tests check that the
directory lists both readers after two reads and only the writer after
a write.

## Category G — MMU and TLB (SV32) (3.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| G1 | When `satp.MODE = 1` (SV32) performs a two-level page-table walk (10-bit VPN[1]/VPN[0], 12-bit page offset), assembling the physical address from the leaf PTE's PPN plus offset; TLB probed first and filled on a miss; `satp.MODE = 0` (BARE) and `-mmu off` bypass translation entirely (physical == virtual); `-tlb 0` disables the TLB (walk every time). | -0.0 |
| G2 | Translation correct, but a minor issue: TLB not invalidated when `satp` changes (stale mappings survive a page-table switch), OR a superpage/megapage leaf at level 1 not handled while 4 KiB pages work. | -0.75 |
| G3 | One walk error: VPN split or PTE field offsets slightly wrong so a class of addresses mistranslates, OR the TLB returns a hit without checking validity. | -1.75 |
| G4 | Page-table walk not two-level (single-level or wrong stride), OR `-mmu off`/BARE mode does not bypass translation (translates when it must not). | -2.5 |
| G5 | No usable address translation; virtual addresses used directly even in SV32 mode. | -3.5 |

**Self-assessment: G1, no deduction.**

relevant file: mmu.cpp, `translate` on line 107 and `walk` on line 296

### The walk

`walk` (line 296) splits the virtual address into VPN[1] from bits 31:22,
VPN[0] from bits 21:12, and a twelve bit offset (lines 299 and 300). The root table address
comes from satp, and VPN[1] indexes into it.

An entry with a permission bit set is a leaf. One found at the first level
covers four mebibytes, and one found at the second covers four kibibytes.
A megapage has to start on a four mebibyte boundary, so one whose PPN[0]
is not zero is a page fault (line 320).
A second level entry that is not a leaf is a fault, since there is nothing
below it.

`assemble` (line 374) puts the physical page number and the offset back
together, using a twenty two bit offset for a megapage and twelve for a
normal page.

### Faults

The three causes from the writeup are all here:

- an entry with its valid bit clear (lines 310 and 348)
- no leaf found by the last level (line 354)
- the wrong permission bit for the access (lines 325 and 359), which
  `permitted` (line 280)
  checks: X for a fetch, W for a store, R for a load

An address outside RAM is an access fault instead (line 157), which is a
different thing and parks with a different reason.

### The TLB

`tlb_lookup` (line 397) is checked before any walk happens, and only after
satp has been read, which is the order the writeup asks for. A hit skips
the walk entirely and costs no cycles.

A row holds what the writeup lists: the physical page number, the virtual
page number, whether it is a megapage, the access bits, and the fields
the eviction policy needs. `tlb_insert` (line 420) takes an empty slot
when there is one and otherwise evicts by the policy `-tlbE` sets, which
defaults to LRU.

The tests check that a translation survives the page tables being wiped,
which can only happen if it came from the TLB.

### The bypass paths

`translation_on` (line 216) is false when the machine has no MMU or when
satp's mode bit is clear, and then the physical address is the virtual
one. The bounds check still happens, so an address past the end of memory
is still an access fault.

`-tlb 0` gives a zero length table, so every lookup misses and every
translation walks, and nothing is ever kept (line 422).

### Flushing

Every translation in the TLB came from the tables satp pointed at when
it was walked. `translate` compares satp against the value the TLB was
filled under and flushes everything when it has changed (line 125), so
switching page tables never leaves an old mapping behind. A test points
satp at a second set of tables that maps the same page somewhere else,
and the translation follows the new tables.

`flush_all` and `flush_address` (lines 161 and 170) are what SFENCE.VMA
calls, from the memory stage (memory_stage.cpp line 224). The writeup
says it takes four forms depending on its two registers, and with no
address space IDs in this machine those collapse to flushing everything
(rs1 is x0) or flushing one address. A test runs SFENCE.VMA through the
stage and checks that the next translation walks again.

## Category H — Structural Stalls and Multi-Cycle Memory (2.0 pts)

| Step | Criterion | Deduction |
|---|---|---|
| H1 | When an access cannot complete in the current tick (miss servicing, page walk, contended lock), the memory stage stalls: the front end is frozen and a bubble is injected downstream so the rest of the pipeline drains, and the stage resumes with the real data once it arrives; no stage advances with data it has not received. | -0.0 |
| H2 | Stalls correctly, but a minor issue: over-stalls (holds more cycles than needed, correct but slow), OR the bubble is injected into the wrong latch while data stays correct. | -0.5 |
| H3 | Multi-cycle memory modeled but the front end is not frozen correctly, so an instruction is dropped or duplicated during the stall. | -1.0 |
| H4 | Memory treated as always single-cycle (no stall on miss/contention), so the pipeline advances with data that has not actually arrived. | -2.0 |

**Self-assessment: H1, no deduction.**

relevant files: memory_stage.cpp, `rising` on line 31; pipeline.cpp,
`falling_edge_waiting` on line 230

### Memory takes real time

Every access reports how many cycles it took. A cache level adds its own
hit latency and whatever the level below charged (cache.cpp line 533), and
a page walk adds the cost of reading the page tables (mmu.cpp line 259).
The seam adds them together (memory_seam.cpp lines 88 and 173).

The numbers themselves are made up, since the writeup gives none. What
matters is that a hit costs one cycle, a miss costs what the deeper level
charged, and the pipeline waits the difference out.

### The stage holds on

`charge` (memory_stage.cpp line 143) takes the latency and keeps the
remainder after the first cycle. While that remainder is above zero,
`busy()` (line 99) is true and the rising edge counts down instead of
picking up a new instruction (line 37).

Nothing reaches writeback while that is happening. `falling` (line 79)
writes a NOP downstream (line 84) until the access is done, so no stage ever sees
data that has not arrived.

### The front end freezes

`Pipeline::rising_edge` (pipeline.cpp line 127) runs the memory stage
first and checks whether it is still working (line 133). If it is, the stages ahead
of it are not run at all this clock, and `falling_edge_waiting` (line 230)
writes none of their latches.

A latch that is not written keeps what it held, so the swap puts the same
instructions back and the front end sees them again next clock. The PC is
not advanced either, since fetch's falling edge never runs.

The tests check that the instruction behind a waiting load still runs
afterward, and that it runs exactly once, which is what H3 is about.

### The difference from a load-use stall

A load-use stall is always one cycle, so the pipeline can assume it
clears. A memory stall lasts as long as the access does, so the condition
is checked again every clock rather than counted.