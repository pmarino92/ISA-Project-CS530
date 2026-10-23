# README.4.md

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

       ./vm -i stdio.elf -mem 512K -harts 2 -bp 32 -bpD 3

3. Or in a configuration file named with `-f`:

       ./vm -i stdio.elf -f machine.cfg

4. The program loads the ELF, sets every HART's program counter to the
   entry point, then runs fetch and decode together for eight clocks on
   HART 0. Each clock prints the instruction fetch read and the one decode
   finished, with its type, ALU operation, destination register, and
   operands. Decode runs a clock behind fetch, so the first clock decodes
   the NOP the latch starts out holding.