/**
 * Name: Philip Marino
 * Date: October 14, 2026
 * Synopsis: Unit tests for the fetch stage. Verifies that four bytes are
 *           read at the program counter and assembled little-endian, that
 *           the instruction reaches the decode latch only on the falling
 *           edge, that the program counter moves forward by one
 *           instruction per clock unless something redirects it, and that
 *           a read running past the end of memory is refused rather than
 *           crashing.
 */

#include "../src/fetch.cpp"

#include <cstdint>
#include <iostream>

static uint32_t failures = 0;

static void check(bool condition, const char *label)
{
    if (condition)
    {
        std::cout << "PASS: " << label << "\n";
    }
    else
    {
        std::cout << "FAIL: " << label << "\n";
        failures += 1;
    }
}

// Builds a one HART machine with a small memory for a test to work in.
static MachineConfig small_machine()
{
    MachineConfig config;
    config.memory_size = 4096;
    config.hart_count = 1;

    return config;
}

// Writes an instruction word into memory at the given address.
static void put_instruction(RAM &memory, uint32_t address, uint32_t word)
{
    memory.write(address, 4, word);
}

// Runs one whole clock: the rising edge, then the falling edge.
static void clock(Fetch &fetch, PipelineLatch &latch)
{
    fetch.rising();
    fetch.falling(latch);
    latch.swap();
}

static void test_reads_the_instruction_at_the_pc()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    put_instruction(machine.memory(), 0x100, 0x00000013);
    hart.set_program_counter(0x100);

    Fetch fetch(hart, 64, 0);
    PipelineLatch latch;

    clock(fetch, latch);

    check(latch.read().inst == 0x00000013, "the instruction at the PC reaches the latch");
}

static void test_assembly_is_little_endian()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    // Laid down one byte at a time so the test does not lean on the same
    // assembly it is checking.
    machine.memory().write(0x200, 1, 0xEF);
    machine.memory().write(0x201, 1, 0xBE);
    machine.memory().write(0x202, 1, 0xAD);
    machine.memory().write(0x203, 1, 0xDE);

    hart.set_program_counter(0x200);

    Fetch fetch(hart, 64, 0);
    PipelineLatch latch;

    clock(fetch, latch);

    check(latch.read().inst == 0xDEADBEEF,
          "the byte at the PC is the least significant one");
}

static void test_reads_exactly_four_bytes()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    // Two instructions back to back. Fetching the first must not pull in
    // any of the second.
    put_instruction(machine.memory(), 0x300, 0x11223344);
    put_instruction(machine.memory(), 0x304, 0xAABBCCDD);

    hart.set_program_counter(0x300);

    Fetch fetch(hart, 64, 0);
    PipelineLatch latch;

    clock(fetch, latch);

    check(latch.read().inst == 0x11223344, "only the four bytes at the PC are read");
}

static void test_pc_advances_by_four()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    put_instruction(machine.memory(), 0x400, 0x00000013);
    hart.set_program_counter(0x400);

    Fetch fetch(hart, 64, 0);
    PipelineLatch latch;

    clock(fetch, latch);
    check(hart.program_counter() == 0x404, "the PC moves forward one instruction");

    clock(fetch, latch);
    check(hart.program_counter() == 0x408, "and again on the next clock");
}

static void test_pc_does_not_move_on_the_rising_edge()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    put_instruction(machine.memory(), 0x500, 0x00000013);
    hart.set_program_counter(0x500);

    Fetch fetch(hart, 64, 0);
    PipelineLatch latch;

    fetch.rising();
    check(hart.program_counter() == 0x500, "the rising edge leaves the PC alone");

    fetch.falling(latch);
    check(hart.program_counter() == 0x504, "the falling edge is what moves it");
}

static void test_latch_is_not_written_until_the_falling_edge()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    put_instruction(machine.memory(), 0x600, 0x12345678);
    hart.set_program_counter(0x600);

    Fetch fetch(hart, 64, 0);
    PipelineLatch latch;

    fetch.rising();
    check(latch.read().inst == NOP_INSTRUCTION,
          "what decode reads is unchanged during the rising edge");

    fetch.falling(latch);
    check(latch.read().inst == NOP_INSTRUCTION,
          "and still unchanged until the latch swaps");

    latch.swap();
    check(latch.read().inst == 0x12345678, "the instruction appears after the swap");
}

static void test_consecutive_instructions_are_fetched_in_order()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    put_instruction(machine.memory(), 0x700, 0x11111111);
    put_instruction(machine.memory(), 0x704, 0x22222222);
    put_instruction(machine.memory(), 0x708, 0x33333333);

    hart.set_program_counter(0x700);

    Fetch fetch(hart, 64, 0);
    PipelineLatch latch;

    clock(fetch, latch);
    check(latch.read().inst == 0x11111111, "the first instruction comes out first");

    clock(fetch, latch);
    check(latch.read().inst == 0x22222222, "then the second");

    clock(fetch, latch);
    check(latch.read().inst == 0x33333333, "then the third");
}

static void test_fetch_follows_a_redirected_pc()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    put_instruction(machine.memory(), 0x800, 0xAAAAAAAA);
    put_instruction(machine.memory(), 0x900, 0xBBBBBBBB);

    hart.set_program_counter(0x800);

    Fetch fetch(hart, 64, 0);
    PipelineLatch latch;

    clock(fetch, latch);
    check(latch.read().inst == 0xAAAAAAAA, "the first instruction is fetched");

    // A branch or jump redirects the PC by setting it outright, and the
    // next fetch picks up from wherever it was put.
    hart.set_program_counter(0x900);

    clock(fetch, latch);
    check(latch.read().inst == 0xBBBBBBBB, "fetch picks up at the redirected address");
    check(hart.program_counter() == 0x904, "and advances from there");
}

static void test_fetch_starts_at_the_elf_entry_point()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    // main.cpp sets every HART's PC to e_entry after the ELF loads, so
    // whatever address that is, the first fetch comes from there.
    uint32_t entry = 0x24F0 % 4096;
    put_instruction(machine.memory(), entry, 0xFEEDFACE);
    hart.set_program_counter(entry);

    Fetch fetch(hart, 64, 0);
    PipelineLatch latch;

    clock(fetch, latch);

    check(latch.read().inst == 0xFEEDFACE, "the first fetch comes from the entry point");
}

static void test_only_the_inst_field_and_pc_is_filled_in()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    put_instruction(machine.memory(), 0xA00, 0x12345678);
    hart.set_program_counter(0xA00);

    Fetch fetch(hart, 64, 0);
    PipelineLatch latch;

    clock(fetch, latch);

    const Instruction &out = latch.read();

    check(out.inst == 0x12345678, "fetch fills in the instruction word");
    check(out.pc == 0xA00, "and the address it came from");
    check(out.left == 0, "left is left for a later stage");
    check(out.right == 0, "right is left for a later stage");
    check(out.result == 0, "result is left for a later stage");
    check(out.disp == 0, "disp is left for a later stage");
    check(out.rd == 0, "rd is left for a later stage");
    check(out.memop == MEMOP_NONE, "memop is left for a later stage");
    check(out.aluop == ALU_ADD, "aluop is left for a later stage");
}

static void test_a_read_past_memory_is_refused()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    // The last instruction in a 4096 byte memory starts at 4092. Anything
    // further would read past the end.
    hart.set_program_counter(4096);

    Fetch fetch(hart, 64, 0);
    PipelineLatch latch;

    clock(fetch, latch);

    check(fetch.had_fault(), "a fetch past the end of memory faults");
    check(latch.read().inst == NOP_INSTRUCTION, "and hands a NOP down the pipeline");
}

static void test_a_fetch_straddling_the_end_is_refused()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    // Three bytes left, which is not enough for an instruction.
    hart.set_program_counter(4093);

    Fetch fetch(hart, 64, 0);
    PipelineLatch latch;

    clock(fetch, latch);

    check(fetch.had_fault(), "a fetch with only part of an instruction left faults");
}

static void test_the_last_instruction_in_memory_is_reachable()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    put_instruction(machine.memory(), 4092, 0xC0FFEE00);
    hart.set_program_counter(4092);

    Fetch fetch(hart, 64, 0);
    PipelineLatch latch;

    clock(fetch, latch);

    check(!fetch.had_fault(), "the instruction ending at the last byte is fetchable");
    check(latch.read().inst == 0xC0FFEE00, "and reads back whole");
}

static void test_fault_clears_on_a_good_fetch()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    put_instruction(machine.memory(), 0xB00, 0x00000013);

    Fetch fetch(hart, 64, 0);
    PipelineLatch latch;

    hart.set_program_counter(4096);
    clock(fetch, latch);
    check(fetch.had_fault(), "a bad fetch sets the fault flag");

    hart.set_program_counter(0xB00);
    clock(fetch, latch);
    check(!fetch.had_fault(), "a good fetch after it clears the flag");
}

static void test_each_hart_fetches_from_its_own_pc()
{
    MachineConfig config;
    config.memory_size = 4096;
    config.hart_count = 2;

    Machine machine(config);

    put_instruction(machine.memory(), 0xC00, 0x11111111);
    put_instruction(machine.memory(), 0xD00, 0x22222222);

    machine.hart(0).set_program_counter(0xC00);
    machine.hart(1).set_program_counter(0xD00);

    Fetch fetch0(machine.hart(0), 64, 0);
    Fetch fetch1(machine.hart(1), 64, 0);

    PipelineLatch latch0;
    PipelineLatch latch1;

    clock(fetch0, latch0);
    clock(fetch1, latch1);

    check(latch0.read().inst == 0x11111111, "one HART fetches from its own PC");
    check(latch1.read().inst == 0x22222222, "the other fetches from its own");
}

static void test_fetch_owns_a_branch_predictor()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    Fetch fetch(hart, 32, 2);

    check(fetch.branch_predictor().row_count() == 32, "the table is sized by -bp");
    check(fetch.branch_predictor().predict(0x1000) == 2, "and seeded with the -bpD default");

    Fetch disabled(hart, 0, 0);
    check(!disabled.branch_predictor().is_enabled(), "-bp 0 leaves prediction off");
}

static void test_pc_travels_with_the_instruction()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    put_instruction(machine.memory(), 0x900, 0x11111111);
    put_instruction(machine.memory(), 0x904, 0x22222222);

    hart.set_program_counter(0x900);

    Fetch fetch(hart, 64, 0);
    PipelineLatch latch;

    clock(fetch, latch);
    check(latch.read().pc == 0x900, "the instruction carries the address it came from");

    // The HART's PC has already moved on, so decode could not work this
    // out on its own. AUIPC and the PC-relative branches need it.
    check(hart.program_counter() == 0x904, "even though the HART's PC has moved past it");

    clock(fetch, latch);
    check(latch.read().pc == 0x904, "the next instruction carries its own address");
}

int main()
{
    test_reads_the_instruction_at_the_pc();
    test_assembly_is_little_endian();
    test_reads_exactly_four_bytes();
    test_pc_advances_by_four();
    test_pc_does_not_move_on_the_rising_edge();
    test_latch_is_not_written_until_the_falling_edge();
    test_consecutive_instructions_are_fetched_in_order();
    test_fetch_follows_a_redirected_pc();
    test_fetch_starts_at_the_elf_entry_point();
    test_only_the_inst_field_and_pc_is_filled_in();
    test_a_read_past_memory_is_refused();
    test_a_fetch_straddling_the_end_is_refused();
    test_the_last_instruction_in_memory_is_reachable();
    test_fault_clears_on_a_good_fetch();
    test_each_hart_fetches_from_its_own_pc();
    test_fetch_owns_a_branch_predictor();
    test_pc_travels_with_the_instruction();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}