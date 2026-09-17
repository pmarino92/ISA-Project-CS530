# Building and Running

Philip Marino — CS530 Part I

## Requirements

A C++17 compiler.

## Build

All of the `.cpp` files need to be in the same directory. From there:

    g++ -std=c++17 -Wall -Wextra -Werror -o vm main.cpp

**Only `main.cpp` is passed to the compiler.** Every other file carries
`#pragma once` and includes what it depends on, so the program builds as
a single translation unit. Naming the other files on the command line as
well would define everything twice and fail to link.

The build is clean. `-Werror` is on, so any warning at all would stop it.

## Run

    ./vm -i <input file> [switches]

`-i` is required. For Part I the file is not read yet, so any file will
do if you just want to see the machine come up:

    touch prog.bin
    ./vm -i prog.bin

That prints the resolved configuration and one line per HART:

    input file:    prog.bin
    output file:   -
    memory size:   1048576 bytes
    harts:         4
    frequency:     100 Hz
    RV32M:         on
    RV32A:         on
    MMU:           on

    hart 0: mhartid=0 pc=0x00000000 satp=0 x0=0
    hart 1: mhartid=1 pc=0x00000000 satp=0 x0=0
    hart 2: mhartid=2 pc=0x00000000 satp=0 x0=0
    hart 3: mhartid=3 pc=0x00000000 satp=0 x0=0

A configuration file goes in with `-f`. Switches on the command line
override the file, and the file overrides the defaults:

    ./vm -i prog.bin -f machine.conf -mem 8M

## Files

| File | What it holds |
|---|---|
| `main.cpp` | Entry point, and the only file compiled |
| `machine.cpp` | The machine core: the `Machine` and `Hart` classes |
| `ram.cpp` | `RAM`, the physical memory |
| `register_file.cpp` | `RegisterFile`, the 32 integer registers |
| `csr.cpp` | `CSRFile`, the control and status registers |
| `config.cpp` | `MachineConfig` and the table of every switch |
| `resolve_config.cpp` | Applies defaults, then the file, then the switches |
| `command_line.cpp` | Parses the switches |
| `config_file.cpp` | Parses the `-f` file |
| `config_convert.cpp` | Validates every value once, after precedence |
| `util.cpp` | Size and frequency suffix parsing, sign extension |

The rubric defense is in `RUBRIC.1.md`, which points at specific files
and line numbers for each graded item.
