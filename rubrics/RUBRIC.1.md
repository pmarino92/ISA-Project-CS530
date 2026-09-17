# RUBRIC.1.md — Part I Rubric Defense

## Category A — Build and Structure (0.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| A1 | Compiles cleanly, machine core in its own file, no external dependencies. | -0.0 |
| A2 | Compiles but emits warnings that indicate real problems (e.g., truncation, unused results on config parsing). | -0.25 |
| A3 | Compiles only after trivial fixes (missing include/import, one typo), OR machine core is not separated into its own file. | -0.5 |
| A4 | Does not compile; requires nontrivial edits to build. | -0.5 |

**Self-assessment: A1, no deduction.**

relevant files: machine.cpp which holds the machine core, and main.cpp
which is the only file handed to the compiler

### Compiles cleanly

With all eleven source files in one directory, the whole program builds
with one command:

    g++ -std=c++17 -Wall -Wextra -Werror -o vm main.cpp

Only `main.cpp` is named. Every other source file carries `#pragma once`
and includes the files it depends on by plain name, so the program comes
together as a single translation unit rather than as separately compiled
objects, and the includes resolve as long as the files sit beside each
other. Handing the other files to the compiler as well would define
everything twice and fail to link, so please build it exactly as written
above. `main.cpp` is the only file without `#pragma once`, since it is
the root and is never included by anything. `-Werror` is on, so any
warning at all stops the build; it finishes with no warnings and no
errors, and produces the `vm` binary and nothing else. Run it with
`./vm -i <input file> [switches]`.

### Machine core in its own file

The machine core is `machine.cpp`. It holds two classes:

- `Machine` (line 89) owns the physical memory and the HARTs, and is
  constructed entirely from a `MachineConfig`.
- `Hart` (line 21) owns the state belonging to one HART: its register
  file, its program counter, and its control and status registers.

### No external dependencies

The project uses only the C++ standard library. No third-party libraries
are used anywhere.

## Category B — Configuration Parsing and Precedence (1.0 pts)

| Step | Criterion | Deduction |
|---|---|---|
| B1 | All switches parse; config file parses (`#` comments, whitespace-separated key/value, last-duplicate-wins); precedence is correct; `-mem` accepts no-suffix/`K`/`M`/`G`. | -0.0 |
| B2 | Minor gap: one or two switches or the `-mem` suffixes mishandled, but precedence is correct. | -0.25 |
| B3 | Precedence is wrong in one direction (e.g., file overrides CLI, or defaults override the file). | -0.50 |
| B4 | Config file not supported, OR precedence largely non-functional; only some CLI switches work. | -0.75 |
| B5 | Configuration essentially unimplemented (defaults only, switches ignored). | -1.0 |

**Self-assessment: B1, no deduction.**

relevant files: resolve_config.cpp which applies the three layers in
precedence order, command_line.cpp for the switches, config_file.cpp for
the -f file, config.cpp which holds the key table and the MachineConfig
struct, config_convert.cpp which validates every value once, and util.cpp
for the size and frequency suffix parsers

### All switches parse

Every switch in the specification's table is a key in `default_config_map`
in `config.cpp` (line 137). All 30 keys are assigned on lines 141-175.

`parse_command_line` in `command_line.cpp` (line 52) strips the leading
dash from each argument (line 64) and looks the result up in that map (line 65).

Fatal errors: an argument not attached to a switch (line 58), an
unknown switch (line 64), and a switch with no value (line 70).

### Config file parses

`parse_config_file` in `config_file.cpp` (line 75) handles each line:

- **`#` comments** — `strip_comment` (line 31) drops everything from the
  first `#` to the end of the line. It runs before the key and value are
  split (line 89), so an inline comment cannot end up attached to a
  value, and a line that is entirely a comment becomes empty.
- **Whitespace-separated key/value** — the key runs to the first space or
  tab (line 99) and the value is everything after it (line 109), with
  surrounding whitespace removed by `trim` (line 50). Any number of
  spaces or tabs between them is accepted.
- **Ignored lines** — a line that is empty after comment stripping and
  trimming is skipped (line 93). This covers blank lines and lines made
  up only of whitespace.
- **Last-duplicate-wins** — the file is read top to bottom and each key
  assigns into the map (line 130), so a later occurrence of a key
  overwrites an earlier one.
- **Excluded keys** — `is_excluded_key` (line 22) rejects `f`, `i`, and
  `o`, checked at line 118 before the map lookup so they produce their
  own message.
- **Unknown keys** — a key not present in the map is a fatal error
  (line 124).

Every error message names the line number it came from.

### Precedence is correct

`resolve_config` in `resolve_config.cpp` (line 35) applies the three
layers in order onto one map:

1. **Defaults** — `default_config_map()` seeds every key (line 40).
2. **Config file** — `find_config_file_switch` (`command_line.cpp`,
   line 21) scans the command line for `-f` only (line 44). This pass is
   separate so the file can be read before any switch is applied.
   `parse_config_file` then overwrites whatever the file specifies
   (line 53).
3. **Command line** — `parse_command_line` overwrites whatever the
   switches specify (line 60).

Because each layer assigns into the same map and the command line is
applied last, the command line wins over the file and the file wins over
the defaults. The position of `-f` among the other switches does not
matter, since the file is always read before any switch is applied.

test commands: 
These need a prog.bin to exist, since a missing -i is fatal. an empty file works: touch prog.bin
Put `mem 8M` and `harts 2` in a
file called `test.conf`, then run these three:

    ./vm -i prog.bin
    ./vm -i prog.bin -f test.conf
    ./vm -i prog.bin -f test.conf -mem 2M

The first shows the defaults, 1048576 bytes and 4 harts. The second
shows the file winning over them, 8388608 bytes and 2 harts. The third
shows the switch winning over the file, 2097152 bytes with harts still
at 2 from the file.

### -mem accepts no-suffix/K/M/G

`parse_size` in `util.cpp` (line 26) reads a decimal number followed by
an optional one-character suffix. A bare number is a count of bytes.
`K`, `M`, and `G` multiply by 1024, 1024², and 1024³ (lines 58–76), so
`1K` is 1024 bytes and `1M` is 1,048,576 bytes. Lowercase suffixes are
also accepted.

The digits are read one at a time (lines 81–92) and checked for overflow
before each multiply, so a value too large for a 32-bit address space is
rejected rather than wrapping. Bad input is rejected: a
multi-character suffix (line 51), an unknown suffix (line 75), and
anything that is not a digit, which covers a decimal point, a sign, and
surrounding whitespace.

The same function reads the three cache size switches, so `-cS1`,
`-cS2`, and `-cS3` accept the same suffixes.

`-hz` uses a separate function, `parse_frequency` (line 119), because
its suffixes are decimal rather than binary: `1K` is 1000 hertz, not
1024 (lines 145–163).

### Invalid values

Every value is validated once by `convert_config` in `config_convert.cpp`
(line 253), after all three layers have been resolved. Because validation
happens after precedence, a bad value is caught the same way whether it
came from the command line or the file.

Value parsers: `parse_integer` (line 22), `parse_on_off` (line 54),
`parse_write_policy` (line 75), `parse_eviction_policy` (line 96),
`parse_coherency` (line 123), and `parse_cache_type` (line 151), which
handles `dm`, `fa`, and `sa,<exponent>`.

Range checks: `-harts` must be 1 through 16 (line 299), `-cL` must be 0
through 3 (line 311), `-bpD` must be 0 through 3 (line 350). A missing
`-i` is a fatal error (line 263).

## Category C — Machine Memory (0.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| C1 | Allocates exactly `mem` bytes; address N indexes byte N; not pre-populated. | -0.0 |
| C2 | Allocated but size is off (rounding, unit error) or wrongly zero-initialized against spec. | -0.25 |
| C3 | Allocation present but not byte-addressable as specified (e.g., word-indexed). | -0.4 |
| C4 | No usable memory allocation. | -0.5 |

**Self-assessment: C1, no deduction.**

relevant file: ram.cpp which holds the whole RAM class

### Allocates exactly mem bytes

`RAM` is in `ram.cpp`. Its constructor (line 17) takes a byte count and
allocates exactly that many bytes (line 18). Nothing is rounded up.

The count reaches the constructor unchanged. The `convert_config` function in
`config_convert.cpp` reads the `-mem` value with `parse_size` (line 287)
into `MachineConfig::memory_size`, and `Machine`'s constructor in
`machine.cpp` (lines 92-93) hands that field straight to `RAM`. The field is a `uint64_t` (`config.cpp`,
line 78) because `-mem 4G` is 4,294,967,296 bytes, one past what 32 bits
holds. Running the program confirms it: `-mem 1000` gives 1000 bytes,
`1234567` gives 1234567, `1K` gives 1024, `1M` gives 1048576, and `4G`
gives 4294967296. That figure comes from the RAM object rather than from the configuration, so nothing between the switch and the allocation rounded or truncated it.

### Address N indexes byte N

Memory is a flat array of `uint8_t` (line 83), so one element is one
byte. `read` (line 35) and `write` (line 65) use the address directly as
the index, `mem[address + i]` at lines 49 and 76, with no divide, shift,
or word granularity anywhere in the class, so address 31 is byte 31.
Multi-byte accesses are built from those byte indexes, assembled
little-endian with the byte at the address itself least significant
(lines 44-50 and 74-77), and because indexing is per byte, unaligned
accesses work as RV32 requires. `is_in_bounds` (line 99) checks against
the byte count so valid addresses run 0 through `size() - 1`, and it
forms the sum in 64 bits (line 101) so an address near the top of the
32-bit space cannot wrap and look in bounds; `is_valid_access` (line 87)
rejects any size that is not 1, 2, or 4.

### Not pre-populated

Line 18 uses the array form of `new` with no parentheses:

```cpp
mem(new uint8_t[size])
```

Writing `new uint8_t[size]()` with the empty parentheses, or using a `std::vector<uint8_t>`, would zero the whole allocation instead. Neither is used, so memory holds whatever the heap held and nothing is put there until the ELF loader in Part II.

## Category D — Register File and x0 Semantics (1.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| D1 | 32 registers behind a read/write API; reads of x0 return 0; writes to x0 are discarded; enforced inside the API. | -0.0 |
| D2 | x0 semantics correct, but enforced ad hoc at call sites rather than inside the API (fragile for later parts). | -0.5 |
| D3 | Reads of x0 return 0 but writes to x0 are not discarded (or vice versa). | -0.75 |
| D4 | No read/write API (registers accessed as a raw array), OR x0 not special-cased at all. | -1.0 |
| D5 | Register file missing or wrong width/count. | -1.5 |

**Self-assessment: D1, no deduction.**

relevant file: register_file.cpp which holds the RegisterFile class.

### 32 registers behind a read/write API

The storage is a `std::array<uint32_t, 32>` (line 47), so the count and
the width are both fixed by the type: exactly 32 registers, each a full
32 bits, x0 through x31. The constructor (line 19) zeroes all of them.
The only way in or out is `read` (line 25) and `write` (line 36), which
take a register number and a value and hand back nothing else. Each HART
owns one of these register files  (`machine.cpp`, line 83) and exposes it by
reference through `registers()` (lines 55 and 60), so callers reach the
same two functions rather than the array.

### Reads of x0 return 0 and writes to x0 are discarded

`read` checks for index 0 first and returns a literal 0 (lines 27-30),
so x0 reads as zero no matter what is in the slot. `write` checks the
same thing and returns immediately (lines 38-41), so the assignment on
line 43 never runs for x0 and the write is simply thrown away. Nothing
is written and nothing neighboring is touched. 

### Enforced inside the API

Both checks live in `RegisterFile` itself, at the top of `read` and
`write`. `regs` is private (line 46) and there is no accessor that hands
out the array, a pointer, or a reference to an element, so there is no
path to a register that skips the index check. Those two `if (index ==
0)` lines are also the only x0 special-casing in the project no caller
repeats the check, and none needs to. 

## Category E — PC, Stack Pointer, and CSRs (1.0 pts)

| Step | Criterion | Deduction |
|---|---|---|
| E1 | PC present and non-addressable; all CSRs present with correct numbers and read/write behavior (`mhartid` read-only, `satp` hardwired to 0 when `-mmu off`). | -0.0 |
| E2 | One or two CSRs missing/wrong number, OR `satp`/`mhartid` special behavior not honored. | -0.5 |
| E3 | PC missing OR CSRs largely absent. | -0.75 |
| E4 | PC and CSRs essentially unimplemented. | -1.0 |

**Self-assessment: E1, no deduction.**

relevant files: machine.cpp for the PC, csr.cpp for the CSRFile class.

### PC present and non-addressable

Each HART holds its own program counter as a private `uint32_t`
(`machine.cpp`, line 82), started at 0 by the constructor (line 26). It
is not a member of the register file, it has no CSR number, and it lives
nowhere in RAM, so no load, store, or register access can reach it. The
only way to touch it is the three functions on lines 39, 44, and 50:
read it, set it to an address, or step it forward by four, which is the
size of an RV32 instruction. Because the PC belongs to the HART rather
than to the machine, several HARTs run at their own positions without
interfering.

### All CSRs present with correct numbers

The eight CSR numbers are named constants at the top of `csr.cpp`
(lines 18-25), each matching the numbers in the writeup's CSR table: `mhartid` at
0xF14, `satp` at 0x180, `cycle` at 0xC00, `time` at 0xC01, `instret` at
0xC02, and the high halves `cycleh`, `timeh`, and `instreth` at 0xC80,
0xC81, and 0xC82. `read` (line 45) answers every one of them and returns
false for anything else (line 97), so an unimplemented number is refused
rather than silently reading as zero, and the caller's value is left
untouched. The three counters are kept as 64-bit values and sliced into
halves by `low_half` and `high_half` (lines 156 and 161), which is how
one 64-bit counter shows up as two 32-bit CSRs.

### mhartid is read-only

`mhartid` is set once from the HART's id in the constructor (line 31)
and never assigned again. `write` (line 109) has no branch that touches
it: anything that is not `satp` falls through to the `is_implemented`
check (line 123), which returns true and discards the write. So the
write reports success, but the value does not change.
Every other read-only register, the six counter halves included, is
covered by that same path.

### satp is hardwired to 0 when -mmu is off

The CSR file is told at construction whether the MMU is on
(`machine.cpp`, line 28, passing `config.mmu_enabled`), and it keeps
that as `mmu_on` (`csr.cpp`, line 35). `satp` starts at 0 (line 32).
Writing it is the one special case in `write` (lines 111-121): the value
is stored only when `mmu_on` is true (line 115), so with `-mmu off` the
write goes nowhere and `satp` reads 0 no matter what is written. The
write still returns true, since a hardwired register is not an error to
write. With `-mmu on` the value is kept and reads back. Each HART has
its own `satp`, so mapping one does not affect another.

### Stack pointer

The writeup says the start code in the library sets the stack
pointer and that the machine leaves it uninitialized per HART, so
nothing here writes x2. Each HART's register file starts at zero
(`register_file.cpp`, line 19) and only the read/write API can change
it, so x2 holds whatever the start code puts there and nothing else.
Because the register file belongs to the HART (`machine.cpp`, line 83),
each one gets its own uninitialized stack pointer rather than sharing.

## Category F — Sign Extension (0.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| F1 | Correct for all sign-bit positions; contains no loops and no if/else/ternary/switch. | -0.0 |
| F2 | Correct output, but uses a conditional or ternary (violates the branchless restriction). | -0.15 |
| F3 | Correct output, but uses a loop (violates the restriction), OR fails on a subset of sign-bit positions. | -0.35 |
| F4 | Function present but incorrect for the common cases, OR relies on the host to sign-extend. | -0.5 |

**Self-assessment: F1, no deduction.**

relevant file: util.cpp, the `sign_extend` function on line 216

### Correct for all sign-bit positions

`sign_extend` takes the value and the bit index of its sign, so a 12-bit
I-type immediate is passed a sign bit of 11. Line 218 puts a single 1 at
that position, and line 222 clears everything above it, so junk in the
high bits cannot change the answer and a caller passing a dirty value
gets the same result as one passing a clean one. Line 227 does the work:
flipping the sign bit and then subtracting it. When the sign bit is set
it ends up subtracted twice, which is exactly the two's complement
correction that turns the narrow negative number into a 32-bit one; when
it is clear the same amount is added and then taken back off, leaving
the value alone. The two cases fall out of one expression, which is why
no branch is needed to tell them apart. The widest case works too: at
sign bit 31 the shift on line 222 runs off the top of the word and
leaves an all-ones mask, which is the right mask for a field that is
already 32 bits wide. Checks across the ISA's immediates: 0xFFF as
12 bits gives 0xFFFFFFFF, 0x800 as 12 bits gives 0xFFFFF800, 0x7FF stays
0x000007FF, 0x100000 as 21 bits gives 0xFFF00000, 0x80 as 8 bits gives
0xFFFFFF80, and a 1 as a single bit gives 0xFFFFFFFF.

### No loops and no conditionals

The body is three statements and contains no `if`, no `else`, no
ternary, no `switch`, and no `for`, `while`, or `do`. Nothing walks the
bits one at a time and nothing tests the sign to pick a path; the mask,
the and, the xor, and the subtract are the whole function. The compiled
code shows the same thing. At -O2 the function is eight instructions
with no branch of any kind in it, conditional or otherwise.