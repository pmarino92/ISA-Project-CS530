# RUBRIC.2.md — Part II Rubric Defense - Philip Marino

## Files submitted

- `elf.cpp` — new, the whole ELF loader in it's own
- `ram.cpp` — changed, added `write_block` and `zero_block`
- `main.cpp` — changed, loads the ELF and sets every HART's PC

Build: `g++ -std=c++17 -Wall -Wextra -Werror -o vm main.cpp`
Run: `./vm -i stdio.elf`

I checked my loader against `stdio.elf` and the `memdump.bin` that `viewelf`
produces. I get the same three loadable segments, skip the same two headers,
get the same entry point of 0x24f0, and every byte I load matches the dump.

## Category A — Build and Structure (0.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| A1 | Compiles cleanly, ELF loader in its own file, no external dependencies. | -0.0 |
| A2 | Compiles but emits warnings that indicate real problems (e.g., truncation, signedness, unaligned reads on header fields). | -0.25 |
| A3 | Compiles only after trivial fixes (missing include/import, one typo), OR loader is not separated into its own file. | -0.5 |
| A4 | Does not compile; requires nontrivial edits to build. | -0.5 |

**Self-assessment: A1, no deduction.**

relevant file: elf.cpp

Only `main.cpp` goes to the compiler, same as Part 1, and it builds clean
with `-Werror` on. `elf.cpp` has the loader and nothing else. The only other
file of mine it includes is `ram.cpp` (line 13), since the loader has to put
the bytes somewhere. Everything else is standard library.

## Category B — ELF Header Parsing and Validation (2.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| B1 | All header fields read at correct offsets/sizes; validates `e_ident` (`\x7fELF`), `e_type` (executable), `e_machine` (RISC-V = 243), and `e_bitsize` (32-bit); rejects invalid files gracefully. | -0.0 |
| B2 | Header parsed correctly, but one of the four validation checks is missing or too weak (e.g., checks magic but not `e_machine`). | -0.5 |
| B3 | Two or more validation checks missing, OR one header field read at a wrong offset/size that happens not to break the test files. | -1.0 |
| B4 | Header field offsets are systematically wrong (e.g., 64-bit layout assumed), OR validation is essentially absent (loads anything). | -1.75 |
| B5 | Header not meaningfully parsed; `e_entry` / `e_phoff` / `e_phnum` not obtained correctly. | -2.5 |

**Self-assessment: B1, no deduction.**

relevant file: elf.cpp, `parse_elf_header` on line 156

### Fields read at correct offsets and sizes

I put the offsets in named constants on lines 21-32, copied from the 32-bit
header table in the writeup. The header is 52 bytes, not 64 like the 64-bit
layout. One-byte fields use `read_u8` (line 97), two-byte use `read_u16`
(line 108), and four-byte use `read_u32` (line 123). `e_entry` and `e_phoff`
are four bytes here but eight in a 64-bit ELF, which is what would shift
everything after them. The four fields I actually need come out on lines
217-220.

### The four required checks

- `e_ident` — lines 165-172, the first four bytes against 0x7F 'E' 'L' 'F'
- `e_bitsize` — lines 174-179, has to be 1 for 32-bit
- `e_type` — lines 195-200, has to be 2 for executable
- `e_machine` — lines 202-207, has to be 243 for RISC-V

I check three more that the header table lists: `e_endian` has to be 1
(lines 181-186), `e_osabi` has to be 0 (lines 188-193), and `e_version` has
to be 1 (lines 209-214).

### Rejects invalid files gracefully

The size check on line 158 happens before anything gets read, so a file
that's too short gets turned away instead of indexed into. Every rejection
sets a message and returns false, and `main.cpp` prints it and exits
nonzero:

    ./vm -i memdump.bin        error: not an ELF file
    ./vm -i missing.elf        error: cannot open ELF file: missing.elf

Lines 226-234 also make sure the program header table fits in the file. I do
that math in 64 bits because `e_phentsize * e_phnum` can get as big as 65535
squared, which would wrap in 32 bits and look like it fits.

## Category C — Program Header Table Parsing (2.0 pts)

| Step | Criterion | Deduction |
|---|---|---|
| C1 | Seeks to `e_phoff`; iterates exactly `e_phnum` entries of `e_phentsize`/32 bytes; all PH fields read at correct offsets (note `p_flags` at offset 24, unlike 64-bit ELF); filters on `p_type == PT_LOAD`. | -0.0 |
| C2 | Iterates correctly but one PH field read at a wrong offset, OR uses a hardcoded entry size instead of `e_phentsize`/32 where it matters. | -0.5 |
| C3 | Does not filter on `p_type` (attempts to load non-loadable segments), OR miscounts entries (off-by-one on `e_phnum`). | -1.0 |
| C4 | Program header table located or iterated incorrectly (wrong seek base, wrong stride) so segments are read from the wrong offsets. | -1.5 |
| C5 | Program header table not parsed. | -2.0 |

**Self-assessment: C1, no deduction.**

relevant file: elf.cpp, the loop on line 330 and `parse_program_header` on
line 253

### Seeks to e_phoff and iterates e_phnum entries

The loop on line 330 runs `header.phnum` times, and each entry sits at
`phoff + phentsize * i` (line 332), so the first one is right at `e_phoff`
and each one after that is `e_phentsize` further in. I use whatever
`e_phentsize` says instead of hardcoding 32. Line 323 turns away a file that
claims entries smaller than 32 bytes, since then the entries would overlap
and the fields would be garbage. The math on line 332 is in 64 bits so a big
`phoff` or `phnum` can't wrap.

### PH fields read at correct offsets

Constants on lines 45-50: `p_type` at 0, `p_offset` at 4, `p_vaddr` at 8,
`p_filesz` at 16, `p_memsz` at 20, and the header is 32 bytes. `p_flags` is
at offset 24 in this layout instead of 4 like it is in a 64-bit program
header, which is why `p_offset` is the one at 4. `parse_program_header`
(line 253) reads all five as four-byte little-endian values.

### Filters on p_type

Line 346 skips anything that isn't `PT_LOAD`. On `stdio.elf` that means
headers 0 and 4 get skipped and 1, 2, and 3 get loaded, which is what
`viewelf` shows.

## Category D — Segment Loading and Zero-Fill (3.0 pts)

| Step | Criterion | Deduction |
|---|---|---|
| D1 | Copies exactly `p_filesz` bytes from `p_offset` to `p_vaddr`; zero-fills `p_memsz - p_filesz` trailing bytes; handles multiple loadable segments in order. | -0.0 |
| D2 | Correct copy and zero-fill, but a minor issue: does not handle multiple segments robustly, or assumes zeroed memory instead of explicitly zero-filling (works only if RAM starts zeroed). | -1.0 |
| D3 | Loads a valid ELF but silently mishandles `p_memsz > p_filesz` (no zero-fill, or `.bss` left as garbage). | -2.0 |
| D4 | Copies `p_memsz` bytes from the file (reads past on-disk segment data, corrupting memory), OR copies to `p_offset` / `p_paddr` instead of `p_vaddr`. | -2.5 |
| D5 | Segment data not copied into memory correctly (wrong source, wrong destination, or not at all). | -3.0 |

**Self-assessment: D1, no deduction.**

relevant files: elf.cpp, the copy on line 359 and the zero-fill on lines
366-375; ram.cpp, `write_block` (line 85) and `zero_block` (line 113)

### Copies exactly p_filesz bytes from p_offset to p_vaddr

Line 359:

```cpp
memory.write_block(ph.vaddr, &buffer[ph.offset], ph.filesz)
```

It goes to `p_vaddr`, comes from the file buffer at `p_offset`, and copies
`p_filesz` bytes. Not `p_memsz`, and not to `p_offset` or `p_paddr`. The
source pointer is safe because `check_segment` (lines 282-287) already
confirmed `p_offset + p_filesz` is inside the file.

### Zero-fills the remainder

Lines 366-375. The length is `p_memsz - p_filesz`, which can't underflow
because `check_segment` turns away a segment whose `p_memsz` is smaller
(lines 275-279). I write those zeros out with `zero_block` instead of
assuming they're already there, since my machine memory is left
uninitialized when it's allocated.

### Handles multiple segments in order

The loop goes through every header in the order they appear and doesn't
assume they're sorted. On `stdio.elf` the third loadable segment is at
0x3600, which is lower than the second at 0x3708, and both land right. A
segment with `p_filesz` of 0 and a nonzero `p_memsz` works too: the copy
gets skipped (line 357) and the whole thing gets zeroed.

## Category E — Entry Point (1.0 pts)

| Step | Criterion | Deduction |
|---|---|---|
| E1 | PC initialized to `e_entry` from the ELF header after all segments are loaded. | -0.0 |
| E2 | Entry point obtained but applied at the wrong time (e.g., before loading) or to the wrong register/field. | -0.5 |
| E3 | Entry point not set, OR hardcoded to a fixed address instead of `e_entry`. | -1.0 |

**Self-assessment: E1, no deduction.**

relevant files: elf.cpp line 378; main.cpp, the loop that sets each HART's PC

`load_elf` writes the entry point on line 378, after the segment loop is
done. Nothing writes it earlier, so if a load fails partway through, the
caller's value is left alone. The value is `e_entry`, read at offset 24
(line 217), and it's never hardcoded.

`main.cpp` then sets every HART's program counter to it, since the writeup
says all HARTs start at the entry point and the library's start code reads
`mhartid` to park the ones it can't control yet.

    ./vm -i stdio.elf

    hart 0: mhartid=0 pc=0x000024f0 satp=0 x0=0
    hart 1: mhartid=1 pc=0x000024f0 satp=0 x0=0
    hart 2: mhartid=2 pc=0x000024f0 satp=0 x0=0
    hart 3: mhartid=3 pc=0x000024f0 satp=0 x0=0

## Category F — Robustness and Endianness (1.0 pts)

| Step | Criterion | Deduction |
|---|---|---|
| F1 | All multi-byte header/PH fields interpreted little-endian; malformed or non-conforming files are rejected with a clear error, no crash or out-of-bounds access. | -0.0 |
| F2 | Little-endian handling correct, but bounds/error handling is weak (e.g., a segment whose `p_vaddr + p_memsz` exceeds RAM is not caught). | -0.5 |
| F3 | Endianness assumed from the host without translation (works only on little-endian hosts), OR malformed input causes a crash/undefined behavior. | -1.0 |

**Self-assessment: F1, no deduction.**

relevant file: elf.cpp, the readers on lines 108 and 123, `check_segment` on
line 269

### Little-endian without assuming the host

I build every multi-byte field out of its bytes with shifts, in `read_u16`
(line 108) and `read_u32` (line 123), with the byte at the offset being the
least significant one. I don't cast a pointer over the buffer or copy bytes
into a struct, since that would just take whatever byte order the host uses
and only happen to work on a little-endian machine. Doing it this way gives
the same answer anywhere.

### No crash or out-of-bounds access

Every read gets bounds-checked first (lines 99, 112, 126), and the sums are
in 64 bits so an offset near the top can't wrap around and look valid. The
parsing code never indexes the buffer on its own, so there's no way to read
past the end of a truncated file. The one place I index directly is the
magic byte comparison (lines 165-168), and that only runs after the size
check on line 158.

### Bounds on segments

`check_segment` (line 269) runs on every loadable segment before anything
gets copied:

- `p_memsz` isn't smaller than `p_filesz` (lines 275-279)
- `p_offset + p_filesz` is inside the file (lines 282-287)
- `p_vaddr + p_memsz` is inside machine memory (lines 290-295)

All three are computed in 64 bits, so a segment whose math would wrap in 32
bits gets caught. `write_block` and `zero_block` bounds-check again on their
own, and both check before touching anything, so a block that gets turned
away leaves memory alone.

    ./vm -i stdio.elf -mem 4K
    error: segment does not fit in machine memory