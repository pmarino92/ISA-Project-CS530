# RUBRIC.1.md — Part I Rubric Defense

## Category A — Build and Structure (0.5 pts)

| Step | Criterion | Deduction |
|---|---|---|
| A1 | Compiles cleanly, machine core in its own file, no external dependencies. | -0.0 |
| A2 | Compiles but emits warnings that indicate real problems (e.g., truncation, unused results on config parsing). | -0.25 |
| A3 | Compiles only after trivial fixes (missing include/import, one typo), OR machine core is not separated into its own file. | -0.5 |
| A4 | Does not compile; requires nontrivial edits to build. | -0.5 |

**Self-assessment: A1, no deduction.**

### Compiles cleanly

Build command: 

g++ -std=c++17 -Wall -Wextra -Werror -o vm main.cpp

Quick note on building:

Only `main.cpp` is passed to the compiler. Each source file carries
`#pragma once` and includes the sources it depends on, so the program
compiles as a single translation unit. Passing the other files to the
compiler as well would produce duplicate symbol errors.

`-Werror` is on, so the build fails on any warning. It builds with no
warnings and no errors.

Run with:

./vm -i input file [switches]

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