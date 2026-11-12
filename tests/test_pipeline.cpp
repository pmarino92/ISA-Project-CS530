/**
 * Name: Philip Marino
 * Date: November 6, 2026
 * Synopsis: Unit tests for the pipeline. Covers the load-use stall, branch
 *           squashing and redirect, the predictor being updated with the
 *           real outcome, and forwarding working through a full run rather
 *           than against hand-built latches.
 */

#include "../src/pipeline.cpp"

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

static uint32_t make_r(uint32_t funct7, uint32_t rs2, uint32_t rs1,
                       uint32_t funct3, uint32_t rd, uint32_t opcode)
{
    return (funct7 << 25) | (rs2 << 20) | (rs1 << 15) |
           (funct3 << 12) | (rd << 7) | opcode;
}

static uint32_t make_i(uint32_t imm, uint32_t rs1, uint32_t funct3,
                       uint32_t rd, uint32_t opcode)
{
    return ((imm & 0xFFF) << 20) | (rs1 << 15) |
           (funct3 << 12) | (rd << 7) | opcode;
}

static uint32_t make_b(uint32_t imm, uint32_t rs2, uint32_t rs1, uint32_t funct3)
{
    uint32_t bit12 = (imm >> 12) & 0x1;
    uint32_t bits10_5 = (imm >> 5) & 0x3F;
    uint32_t bits4_1 = (imm >> 1) & 0xF;
    uint32_t bit11 = (imm >> 11) & 0x1;

    return (bit12 << 31) | (bits10_5 << 25) | (rs2 << 20) | (rs1 << 15) |
           (funct3 << 12) | (bits4_1 << 8) | (bit11 << 7) | OPCODE_BRANCH;
}

static uint32_t make_j(uint32_t imm, uint32_t rd)
{
    uint32_t bit20 = (imm >> 20) & 0x1;
    uint32_t bits10_1 = (imm >> 1) & 0x3FF;
    uint32_t bit11 = (imm >> 11) & 0x1;
    uint32_t bits19_12 = (imm >> 12) & 0xFF;

    return (bit20 << 31) | (bits10_1 << 21) | (bit11 << 20) |
           (bits19_12 << 12) | (rd << 7) | OPCODE_JAL;
}

static MachineConfig small_machine()
{
    MachineConfig config;
    config.memory_size = 4096;
    config.hart_count = 1;

    return config;
}

// writes a run of instructions into memory starting at an address
static void put_program(RAM &memory, uint32_t address,
                        const uint32_t *words, uint32_t count)
{
    for (uint32_t i = 0; i < count; i += 1)
    {
        memory.write(address + i * 4, 4, words[i]);
    }
}

static void test_instructions_move_through_the_pipeline()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 10);
    hart.registers().write(6, 20);

    // add x7, x5, x6
    uint32_t program[] = {make_r(F7_BASE, 6, 5, F3_ADD_SUB, 7, OPCODE_OP)};
    put_program(machine.memory(), 0x100, program, 1);
    hart.set_program_counter(0x100);

    Pipeline pipeline(hart, config);

    pipeline.tick();
    check(pipeline.fetch_latch().read().inst == program[0],
          "the instruction reaches decode after one clock");

    pipeline.tick();
    check(pipeline.decode_latch().read().inst == program[0],
          "and execute after two");

    pipeline.tick();
    check(pipeline.execute_latch().read().inst == program[0],
          "and memory after three");
    check(pipeline.execute_latch().read().result == 30, "with the right answer");

    pipeline.tick();
    check(pipeline.memory_latch().read().inst == program[0],
          "and writeback after four");
}

static void test_forwarding_through_a_real_run()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 10);

    // addi x6, x5, 5   -> x6 becomes 15
    // addi x7, x6, 1   -> needs the 15 that is still in flight
    uint32_t program[] = {
        make_i(5, 5, F3_ADD_SUB, 6, OPCODE_OP_IMM),
        make_i(1, 6, F3_ADD_SUB, 7, OPCODE_OP_IMM),
    };

    put_program(machine.memory(), 0x100, program, 2);
    hart.set_program_counter(0x100);

    Pipeline pipeline(hart, config);

    // three clocks puts the first instruction past execute and the second
    // one in it
    pipeline.tick();
    pipeline.tick();
    pipeline.tick();

    check(pipeline.execute_latch().read().result == 15,
          "the first instruction computed its answer");

    pipeline.tick();

    // without forwarding this would read x6 as zero and come out as 1
    check(pipeline.execute_latch().read().result == 16,
          "the second picked up the answer still in flight");
}

static void test_load_use_stalls_the_front_end()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 0x200);

    // lw x6, 0(x5)
    // add x7, x6, x6   -> needs the loaded value
    uint32_t program[] = {
        make_i(0, 5, F3_WORD, 6, OPCODE_LOAD),
        make_r(F7_BASE, 6, 6, F3_ADD_SUB, 7, OPCODE_OP),
    };

    put_program(machine.memory(), 0x100, program, 2);
    hart.set_program_counter(0x100);

    Pipeline pipeline(hart, config);

    // clock 1 fetches the load
    pipeline.tick();
    check(!pipeline.was_stalled(), "nothing stalls on the first clock");

    // clock 2 decodes the load and fetches the add
    pipeline.tick();
    check(!pipeline.was_stalled(), "nor the second");

    // clock 3 puts the load in execute and the add in decode, which is
    // where the hazard turns up
    pipeline.tick();
    check(pipeline.was_stalled(), "the load-use hazard stalls the pipeline");

    uint32_t frozen_pc = hart.program_counter();

    // clock 4 should be past it
    pipeline.tick();
    check(!pipeline.was_stalled(), "and the stall lasts exactly one clock");
    check(hart.program_counter() != frozen_pc, "the PC moves again afterward");
}

static void test_a_stall_sends_a_bubble_downstream()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 0x200);

    uint32_t program[] = {
        make_i(0, 5, F3_WORD, 6, OPCODE_LOAD),
        make_r(F7_BASE, 6, 6, F3_ADD_SUB, 7, OPCODE_OP),
    };

    put_program(machine.memory(), 0x100, program, 2);
    hart.set_program_counter(0x100);

    Pipeline pipeline(hart, config);

    pipeline.tick();
    pipeline.tick();
    pipeline.tick(); // the stall happens here

    check(pipeline.decode_latch().read().inst == NOP_INSTRUCTION,
          "a NOP goes into the latch ahead of decode");
}

static void test_a_stall_holds_the_same_instruction()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 0x200);

    uint32_t program[] = {
        make_i(0, 5, F3_WORD, 6, OPCODE_LOAD),
        make_r(F7_BASE, 6, 6, F3_ADD_SUB, 7, OPCODE_OP),
    };

    put_program(machine.memory(), 0x100, program, 2);
    hart.set_program_counter(0x100);

    Pipeline pipeline(hart, config);

    pipeline.tick();
    pipeline.tick();

    uint32_t before = pipeline.fetch_latch().read().inst;

    pipeline.tick(); // the stall

    check(pipeline.fetch_latch().read().inst == before,
          "decode sees the same instruction again next clock");
}

static void test_no_stall_without_a_load()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 1);

    // two dependent adds. forwarding covers this, so nothing stalls
    uint32_t program[] = {
        make_i(1, 5, F3_ADD_SUB, 6, OPCODE_OP_IMM),
        make_i(1, 6, F3_ADD_SUB, 7, OPCODE_OP_IMM),
    };

    put_program(machine.memory(), 0x100, program, 2);
    hart.set_program_counter(0x100);

    Pipeline pipeline(hart, config);

    bool stalled_anywhere = false;
    for (uint32_t i = 0; i < 6; i += 1)
    {
        pipeline.tick();
        if (pipeline.was_stalled())
        {
            stalled_anywhere = true;
        }
    }

    check(!stalled_anywhere, "dependent adds never stall");
}

static void test_taken_branch_redirects_the_pc()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 42);
    hart.registers().write(6, 42);

    // beq x5, x6, +16 at 0x100, so the target is 0x110
    uint32_t program[] = {make_b(16, 6, 5, 0x0)};
    put_program(machine.memory(), 0x100, program, 1);
    hart.set_program_counter(0x100);

    Pipeline pipeline(hart, config);

    pipeline.tick();
    pipeline.tick();
    pipeline.tick(); // the branch reaches execute here

    check(pipeline.was_squashed(), "a taken branch squashes the pipeline");
    check(hart.program_counter() == 0x110, "and the PC lands on the target");
}

static void test_a_squash_turns_the_front_end_into_bubbles()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 42);
    hart.registers().write(6, 42);

    // a branch followed by two instructions that must never run
    uint32_t program[] = {
        make_b(16, 6, 5, 0x0),
        make_i(1, 0, F3_ADD_SUB, 10, OPCODE_OP_IMM),
        make_i(2, 0, F3_ADD_SUB, 11, OPCODE_OP_IMM),
    };

    put_program(machine.memory(), 0x100, program, 3);
    hart.set_program_counter(0x100);

    Pipeline pipeline(hart, config);

    pipeline.tick();
    pipeline.tick();
    pipeline.tick(); // the squash

    check(pipeline.fetch_latch().read().inst == NOP_INSTRUCTION,
          "what fetch was holding is thrown away");
    check(pipeline.decode_latch().read().inst == NOP_INSTRUCTION,
          "and so is what decode was holding");
}

static void test_untaken_branch_does_not_squash()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 42);
    hart.registers().write(6, 43);

    // beq with unequal registers, so it falls through
    uint32_t program[] = {make_b(16, 6, 5, 0x0)};
    put_program(machine.memory(), 0x100, program, 1);
    hart.set_program_counter(0x100);

    Pipeline pipeline(hart, config);

    pipeline.tick();
    pipeline.tick();
    pipeline.tick();

    check(!pipeline.was_squashed(), "an untaken branch costs nothing");
}

static void test_a_jump_is_followed_by_fetch()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    // jal x1, +32 at 0x100, so the target is 0x120
    uint32_t program[] = {make_j(32, 1)};
    put_program(machine.memory(), 0x100, program, 1);
    hart.set_program_counter(0x100);

    Pipeline pipeline(hart, config);

    pipeline.tick();
    check(hart.program_counter() == 0x120, "fetch follows a jump right away");

    pipeline.tick();
    pipeline.tick();
    check(!pipeline.was_squashed(), "so execute has nothing to fix");
}

static void test_a_correctly_predicted_branch_costs_nothing()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 42);
    hart.registers().write(6, 42);

    // a branch back to itself, taken every time
    uint32_t program[] = {make_b(0, 6, 5, 0x0)};
    put_program(machine.memory(), 0x100, program, 1);
    hart.set_program_counter(0x100);

    Pipeline pipeline(hart, config);

    // run long enough for the history to fill with taken outcomes
    for (uint32_t i = 0; i < 12; i += 1)
    {
        pipeline.tick();
    }

    // by now the predictor should be guessing right, so no more squashes
    bool squashed_late = false;
    for (uint32_t i = 0; i < 6; i += 1)
    {
        pipeline.tick();
        if (pipeline.was_squashed())
        {
            squashed_late = true;
        }
    }

    check(!squashed_late, "once the predictor learns, a taken branch costs nothing");
}

static void test_jalr_redirects_to_a_register()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(1, 0x800);

    // jalr x0, 4(x1), so the target is 0x804
    uint32_t program[] = {make_i(4, 1, 0x0, 0, OPCODE_JALR)};
    put_program(machine.memory(), 0x100, program, 1);
    hart.set_program_counter(0x100);

    Pipeline pipeline(hart, config);

    pipeline.tick();
    pipeline.tick();
    pipeline.tick();

    check(pipeline.was_squashed(), "JALR redirects");
    check(hart.program_counter() == 0x804, "to the register plus the immediate");
}

static void test_the_predictor_learns_a_taken_branch()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 42);
    hart.registers().write(6, 42);

    // a branch back to itself, so it runs over and over
    uint32_t program[] = {make_b(0, 6, 5, 0x0)};
    put_program(machine.memory(), 0x100, program, 1);
    hart.set_program_counter(0x100);

    Pipeline pipeline(hart, config);

    // the history starts at 00 and should fill up with ones
    for (uint32_t i = 0; i < 12; i += 1)
    {
        pipeline.tick();
    }

    check(pipeline.fetch_stage().branch_predictor_view().predict(0x100) == 0x3,
          "a branch taken over and over fills its history");
}

static void test_the_predictor_learns_an_untaken_branch()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 42);
    hart.registers().write(6, 43);

    // an untaken branch, then plenty of room after it
    uint32_t program[] = {
        make_b(16, 6, 5, 0x0),
        make_i(0, 0, F3_ADD_SUB, 0, OPCODE_OP_IMM),
        make_i(0, 0, F3_ADD_SUB, 0, OPCODE_OP_IMM),
        make_i(0, 0, F3_ADD_SUB, 0, OPCODE_OP_IMM),
    };

    put_program(machine.memory(), 0x100, program, 4);
    hart.set_program_counter(0x100);

    Pipeline pipeline(hart, config);

    for (uint32_t i = 0; i < 5; i += 1)
    {
        pipeline.tick();
    }

    check(pipeline.fetch_stage().branch_predictor_view().predict(0x100) == 0x0,
          "an untaken branch leaves its history empty");
}

static void test_execution_continues_after_a_redirect()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 42);
    hart.registers().write(6, 42);

    // the branch at 0x100 jumps over the next two instructions
    uint32_t program[] = {
        make_b(12, 6, 5, 0x0),
        make_i(99, 0, F3_ADD_SUB, 10, OPCODE_OP_IMM), // skipped
        make_i(99, 0, F3_ADD_SUB, 11, OPCODE_OP_IMM), // skipped
        make_i(7, 0, F3_ADD_SUB, 12, OPCODE_OP_IMM),  // the target
    };

    put_program(machine.memory(), 0x100, program, 4);
    hart.set_program_counter(0x100);

    Pipeline pipeline(hart, config);

    // run long enough for the target instruction to reach execute
    bool saw_the_target = false;
    for (uint32_t i = 0; i < 8; i += 1)
    {
        pipeline.tick();

        if (pipeline.execute_latch().read().pc == 0x10C)
        {
            saw_the_target = true;
            check(pipeline.execute_latch().read().result == 7,
                  "the instruction at the target runs");
        }

        // neither skipped instruction should ever get there
        uint32_t executed_pc = pipeline.execute_latch().read().pc;
        if (executed_pc == 0x104 || executed_pc == 0x108)
        {
            check(pipeline.execute_latch().read().inst == NOP_INSTRUCTION,
                  "a skipped instruction never runs");
        }
    }

    check(saw_the_target, "the pipeline reaches the branch target");
}

int main()
{
    test_instructions_move_through_the_pipeline();
    test_forwarding_through_a_real_run();

    test_load_use_stalls_the_front_end();
    test_a_stall_sends_a_bubble_downstream();
    test_a_stall_holds_the_same_instruction();
    test_no_stall_without_a_load();

    test_taken_branch_redirects_the_pc();
    test_a_squash_turns_the_front_end_into_bubbles();
    test_untaken_branch_does_not_squash();
    test_a_jump_is_followed_by_fetch();
    test_jalr_redirects_to_a_register();
    test_a_correctly_predicted_branch_costs_nothing();

    test_the_predictor_learns_a_taken_branch();
    test_the_predictor_learns_an_untaken_branch();
    test_execution_continues_after_a_redirect();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}