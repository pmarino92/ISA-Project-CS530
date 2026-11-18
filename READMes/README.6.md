# README.6.md

## Build Instructions

1. Put all source files in the same directory.
2. Compile with:

       g++ -std=c++17 -Wall -Wextra -Werror -o vm main.cpp

   Only `main.cpp` is passed to the compiler. Every other source file uses
   `#pragma once` and includes what it needs, so the program builds as a
   single translation unit. Passing the other files in as well will fail
   with duplicate definitions.

## Run Instructions

1. Run the machine with an ELF file:

       ./vm -i stdio.elf

2. Configuration switches can be given on the command line:

       ./vm -i stdio.elf -mem 512K -harts 2 -cL 2 -cC snoop -mmu on -tlb 16

3. Or in a configuration file named with `-f`:

       ./vm -i stdio.elf -f machine.cfg

4. The program loads the ELF, sets every HART's program counter to the
   entry point, then runs HART 0's pipeline for twelve clocks. Each line
   shows the instruction that came out of the execute stage with its
   result, and is marked when that clock stalled for a load, waited on
   memory, or squashed on a mispredicted branch.

5. Memory accesses go through the cache levels set by `-cL`, and through
   the MMU when `-mmu` is on and software has set `satp`. A cache miss
   takes several clocks, which the pipeline waits out.