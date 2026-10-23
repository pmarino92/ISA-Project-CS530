# RUBRIC.4.md — Part IV Rubric Defense

## Files submitted

- `decode.cpp` — new, the decode stage
- `instruction.cpp` — changed, added a `pc` field so decode knows the address an instruction came from
- `fetch.cpp` — changed, records that address when it reads the instruction
- `main.cpp` — changed, runs fetch and decode together for a few clocks so both can be seen working

Everything else is the same as Parts 1 through 3.

Build: `g++ -std=c++17 -Wall -Wextra -Werror -o vm main.cpp`
Run: `./vm -i stdio.elf`

Running it on `stdio.elf` decodes the start code correctly. The AUIPC at
0x24f0 comes out with `left=0x24f0`, its own address, and the ADDI after it
comes out with `right=0xfffffb10`, which is -1264 sign extended from twelve
bits.

### A note on the pc field

AUIPC and the PC-relative branches need the address of the instruction
itself, but fetch advances the program counter on its falling edge, so by
the time decode runs the HART's PC has already moved on. I added a `pc`
field to the Instruction struct and fetch records the address it read from.
This was asked about on Discord and Dr. Marz approved it.

## Category A — Build and Structure (0.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| A1 | Compiles cleanly, decode stage in its own file, no external dependencies. | -0.0 |
| A2 | Compiles but emits warnings that indicate real problems (e.g., truncation, signedness on immediate assembly, unaligned field reads). | -0.25 |
| A3 | Compiles only after trivial fixes (missing include/import, one typo), OR decode is not separated into its own file. | -0.5 |
| A4 | Does not compile; requires nontrivial edits to build. | -0.5 |

**Self-assessment: A1, no deduction.**

relevant file: decode.cpp

Only `main.cpp` goes to the compiler, same as my earlier parts, and it
builds clean with `-Werror` on. I checked this on tesla19 too.

`decode.cpp` has the decode stage and nothing else. It includes
`instruction.cpp` for the pipeline struct, `machine.cpp` for the HART and
its register file, and `util.cpp` for `sign_extend`. Standard library
otherwise.

Every field is pulled out of the instruction word with shifts and masks, so
there are no unaligned or type-punned reads to warn about.

## Category B — Opcode Decode and Type Classification (1.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| B1 | Extracts the 7-bit opcode (`inst[6:0]`); classifies every supported instruction into the correct single type; no opcode resolves to more than one type; unknown opcodes flagged as illegal. | -0.0 |
| B2 | Classification correct, but a minor issue: illegal/unknown opcodes not detected (silently mis-typed), OR one category label wrong while the field layout still matches. | -0.5 |
| B3 | One opcode systematically mapped to the wrong type (e.g., JALR treated as J), so that instruction class decodes incorrectly. | -0.75 |
| B4 | Type classification driven by something other than the opcode (e.g., guessing from funct3), OR two or more opcodes mis-typed. | -1.0 |
| B5 | No usable opcode-based type classification. | -1.5 |

**Self-assessment: B1, no deduction.**

relevant file: decode.cpp, `opcode_of` on line 91 and `type_of` on line 123

### Extracts the 7-bit opcode

`opcode_of` masks off bits 6:0 and nothing else (line 93).

### Classifies into one type

`type_of` (line 123) maps each of the eleven supported opcodes to exactly one
type. The opcode is the only thing it looks at, so nothing else can change
the answer:

| opcode | value | type |
|---|---|---|
| OP, AMO | 0x33, 0x2F | R |
| LOAD, OP-IMM, JALR, SYSTEM | 0x03, 0x13, 0x67, 0x73 | I |
| STORE | 0x23 | S |
| BRANCH | 0x63 | B |
| LUI, AUIPC | 0x37, 0x17 | U |
| JAL | 0x6F | J |

JALR is I type. It jumps the way JAL does, but its target is a register plus
an immediate instead of a PC-relative displacement, so the encoding is I.

### Unknown opcodes flagged as illegal

Anything not in that table falls through to `TYPE_ILLEGAL` (line 156), and
decode stops there and sets its illegal flag (line 562). That flag is what
will park the HART once `hart_status` exists.

## Category C — Field Extraction and Immediate Reconstruction (2.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| C1 | All register/funct fields extracted at correct positions; I/S/B/U/J immediates reassembled correctly (including the scrambled `imm[12\|10:5]`/`imm[4:1\|11]` for B and `imm[20\|10:1\|11\|19:12]` for J); each immediate sign-extended to 32 bits with `sign_extend`. | -0.0 |
| C2 | Immediates correct, but a minor issue: `shamt` for SLLI/SRLI/SRAI not masked to 5 bits, OR one register/funct field read at a slightly wrong position that does not break the test set. | -0.5 |
| C3 | One immediate type reconstructed incorrectly (most commonly B or J bit-scrambling), OR U-type immediate not placed in the upper 20 bits. | -1.0 |
| C4 | Immediate sign extension omitted or done by the host type (works only for positive immediates), OR two or more immediate types reconstructed incorrectly. | -1.75 |
| C5 | Immediates and/or register fields not meaningfully extracted. | -2.5 |

**Self-assessment: C1, no deduction.**

relevant file: decode.cpp, the field extractors on lines 91 through 119 and
the immediate functions on lines 163 through 207

### Register and funct fields

The positions are named constants on lines 46 through 62, matching the
instruction type table: rd at 11:7, funct3 at 14:12, rs1 at 19:15, rs2 at
24:20, funct7 at 31:25. These are the same in every type that has the field
at all, which is why they can be pulled out before the type is known.

### Immediates

Each type gets its own function, since the bits sit in different places:

- **I** (line 163) — bits 31:20 hold imm[11:0], so it comes out in one piece
- **S** (line 170) — bits 31:25 hold imm[11:5] and bits 11:7 hold imm[4:0]
- **B** (line 180) — bits 31:25 hold imm[12|10:5] and bits 11:7 hold
  imm[4:1|11]. Each of the four pieces is shifted into its own place.
- **U** (line 192) — bits 31:12 stay where they are with zeros below
- **J** (line 198) — bits 31:12 hold imm[20|10:1|11|19:12], again rebuilt
  one piece at a time

B and J never store bit 0, since both targets are always even addresses.

### Sign extension

Every immediate except U goes through the Part 1 `sign_extend`, with the
sign bit index of the assembled value: 11 for I and S, 12 for B, 20 for J.
A U immediate already fills the upper twenty bits, so there is nothing above
it to extend into.

Nothing relies on a host type to do the extension.  The running output shows this on a negative immediate: the ADDI at
0x24f4 decodes to `right=0xfffffb10`.

### Shift amounts

A shift only uses five bits, since a 32-bit value cannot shift further than
31. SLLI, SRLI, and SRAI mask their immediate down to those five bits (line
666), while the bits above it are what tells SRAI from SRLI. A non-shift
immediate like ADDI keeps all twelve bits.

## Category D — Operand Selection and Register-File Reads (2.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| D1 | Correct operands per type: R uses rs1/rs2; I uses rs1 + immediate; S uses rs1 (base) + immediate with the store value from rs2 in `strval`; B uses rs1/rs2; register file read on the **rising** edge; `rd` captured for writing types and set to 0 for B/S. | -0.0 |
| D2 | Operands correct, but read timing is wrong (register file read on the falling edge or outside the two-phase discipline), OR `rd` not zeroed for B/S types. | -0.5 |
| D3 | One operand-selection error: store value taken from the wrong register, OR I-type right operand taken from a register instead of the immediate, OR base/offset swapped for S. | -1.0 |
| D4 | Operands not routed through the `left`/`right`/`strval` structure fields (e.g., decoded into loose variables later parts cannot consume), OR register file not read via the read/write API. | -1.75 |
| D5 | Operands not selected/populated in a usable way. | -2.5 |

**Self-assessment: D1, no deduction.**

relevant file: decode.cpp, `select_operands` on line 643

### Operands per type

- **R** (line 647) — both operands come out of the register file, rs1 into
  left and rs2 into right
- **I** (line 656) — rs1 into left, the sign extended immediate into right
- **S** (line 677) — rs1 is the base address and goes into left, the offset
  into right, and the value being stored comes from rs2 into `disp`
- **B** (line 687) — rs1 and rs2 into left and right to be compared, and the
  displacement into `disp`
- **U** (line 697) — covered under Category F
- **J** (line 715) — covered under Category F

### Read on the rising edge

`select_operands` is only called from `rising` (line 607), never from
`falling`. Writeback writes the register file on the falling edge, so the
two phases are what keep a read and a write from landing on the same
register at the same time.

### Routed through the structure

Everything goes into the `Instruction` fields, which is what gets handed to
execute through the latch. Nothing is decoded into a loose variable that a
later stage could not reach.

The register file is read through its `read` API, the same one from Part 1
that enforces x0 reading as zero.

### rd zeroed for B and S

A branch and a store write no register, and the bits where rd sits hold part
of the immediate instead. Those two types set `rd` to 0 (line 582) rather
than keeping whatever those bits happened to be.

## Category E — ALU Operation Decode (1.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| E1 | Correct `AluOp` for all supported instructions; funct7 disambiguates the collisions (ADD/SUB, SRL/SRA, and the M-extension ADD/MUL, SRL/DIVU, etc.); LOAD/STORE forced to ADD; branches use SUB. | -0.0 |
| E2 | Mostly correct, but a minor issue: one funct7 collision resolved wrong (e.g., SRA decoded as SRL), OR the `-m` disable path not honored (M ops decode even when RV32M is off). | -0.5 |
| E3 | funct7 not consulted where required, so a group of same-funct3 instructions all map to one op, OR LOAD/STORE not forced to ADD. | -1.0 |
| E4 | ALU operation not meaningfully derived from the encoding. | -1.5 |

**Self-assessment: E1, no deduction.**

relevant file: decode.cpp, `aluop_of` on line 429, `aluop_for_r_type` on line
241, and `aluop_for_op_imm` on line 363

### funct7 breaks the ties

`aluop_for_r_type` (line 241) looks at funct7 wherever funct3 alone is not
enough:

- funct3 0 with funct7 0x00 is ADD, with 0x20 is SUB (line 287)
- funct3 5 with funct7 0x00 is SRL, with 0x20 is SRA (line 305)
- funct7 0x01 means the whole M extension group, which reuses the same
  funct3 values the base set does (line 243)

`aluop_for_op_imm` (line 382) does the same for SRLI and SRAI. An I type has
no funct7 field, but a shift amount only needs five bits, so the bits above
it carry the same 0x20 that separates the two.

### LOAD and STORE forced to ADD

Both compute an address by adding a base register to an offset, so they are
forced to ADD (line 434) regardless of funct3, which is the access size
rather than an operation.

### Branches use SUB

A branch compares by subtracting (line 441), and every branch condition uses
the same subtraction.

### The -m disable path

With `-m off`, anything in the funct7 0x01 group is not a supported
instruction (line 245) and decode flags it illegal. The base instructions
still decode normally.

### MULH, MULHSU, MULHU

These three want the upper half of the product, which is not one of the
thirteen operations in the ALU table, and the writeup says not to add any
others. They come back unsupported (line 284).

## Category F — Special-Case Instructions and PC-Relative Setup (1.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| F1 | LUI adds the upper immediate to 0; AUIPC adds the upper immediate to the **PC of the AUIPC instruction itself**; JAL is J-type and PC-relative; JALR is correctly treated as **I-type** (rs1 + immediate), not J-type. | -0.0 |
| F2 | Three of the four correct, but one minor slip: AUIPC uses the wrong PC (e.g., PC+4 instead of the instruction's own PC), OR LUI adds to something other than 0. | -0.5 |
| F3 | JALR mis-decoded as J-type (or its target computed PC-relative instead of rs1-relative). | -1.0 |
| F4 | Two or more of LUI/AUIPC/JAL/JALR handled incorrectly, OR their PC-relative setup is absent. | -1.5 |

**Self-assessment: F1, no deduction.**

relevant file: decode.cpp, the U and J branches of `select_operands` on
lines 697 and 715

### LUI adds to zero

LUI puts 0 in left and the upper immediate in right (line 707), so the ALU
adds the immediate to nothing and the result is the immediate itself.

### AUIPC adds to its own PC

AUIPC puts the instruction's own address in left (line 703), using the `pc`
field fetch recorded. Not the address of the instruction after it.

The running output shows this four times in the start code. The AUIPC at
0x24f0 decodes with `left=0x24f0`, the one at 0x24f8 with `left=0x24f8`, and
so on.

### JAL is J type and PC-relative

JAL puts its own address in left and its displacement in `disp` (line 721).
The writeup says the ALU does nothing for a jump, so right is 0 and
writeback is what adds the displacement to the PC.

### JALR is I type

JALR is classified I in `type_of` (line 131), so it goes down the I type path
and gets rs1 in left with the immediate in right. The ALU adds them, which
is the target address. It needs no special case, since that is what the I
type path already does, and nothing about it is PC-relative.