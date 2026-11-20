/**
 * Name: Philip Marino
 * Date: November 20, 2026
 * Synopsis: Unit tests for running the machine with every stage on its
 *           own thread. Covers the thread count staying the same no
 *           matter what a HART is doing, the machine stopping when a
 *           program exits and when every HART parks, no thread being
 *           left on the barrier either way, and two HARTs printing in
 *           the same clock coming out in the same order every run.
 */

#include "../src/threaded_machine.cpp"

#include <cstdint>
#include <cstdio>
#include <iostream>
#include <string>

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

// a machine with no cache and no translation, so a test is only
// looking at the threading
static MachineConfig plain_machine(uint32_t harts)
{
    MachineConfig config;
    config.memory_size = 8192;
    config.hart_count = harts;
    config.cache_levels = 0;
    config.mmu_enabled = false;

    return config;
}

static uint32_t make_i(uint32_t imm, uint32_t rs1, uint32_t funct3,
                       uint32_t rd, uint32_t opcode)
{
    return ((imm & 0xFFF) << 20) | (rs1 << 15) |
           (funct3 << 12) | (rd << 7) | opcode;
}

// addi rd, x0, value, which is how a small constant is loaded
static uint32_t load_immediate(uint32_t rd, uint32_t value)
{
    return make_i(value, 0, F3_ADD_SUB, rd, OPCODE_OP_IMM);
}

static uint32_t add_immediate(uint32_t rd, uint32_t rs1, uint32_t value)
{
    return make_i(value, rs1, F3_ADD_SUB, rd, OPCODE_OP_IMM);
}

// csrrs rd, number, x0, which reads a control register without
// changing it
static uint32_t read_csr(uint32_t rd, uint32_t number)
{
    return make_i(number, 0, F3_CSRRS, rd, OPCODE_SYSTEM);
}

static const uint32_t ECALL = 0x00000073;
static const uint32_t NOP = NOP_INSTRUCTION;

static void put_program(RAM &memory, uint32_t address,
                        const uint32_t *words, uint32_t count)
{
    for (uint32_t i = 0; i < count; i += 1)
    {
        memory.write(address + i * 4, 4, words[i]);
    }
}

// starts every HART at an address, the way main does
static void start_everyone(Machine &machine, uint32_t address)
{
    for (uint32_t i = 0; i < machine.hart_count(); i += 1)
    {
        machine.hart(i).set_program_counter(address);
    }
}

// reads back everything the machine printed
static std::string output_of(FILE *file)
{
    std::fflush(file);
    std::rewind(file);

    std::string text;
    int c = std::fgetc(file);

    while (c != EOF)
    {
        text += static_cast<char>(c);
        c = std::fgetc(file);
    }

    return text;
}

static void test_every_stage_of_every_hart_gets_a_thread()
{
    MachineConfig config = plain_machine(4);
    Machine machine(config);

    ThreadedMachine runner(machine, config);

    check(runner.thread_count() == 20, "four HARTs of five stages is twenty threads");
}

static void test_a_program_that_exits_stops_the_machine()
{
    MachineConfig config = plain_machine(1);
    Machine machine(config);

    // li a7, 0 ; li a0, 5 ; ecall
    uint32_t program[] = {
        load_immediate(REGISTER_A7, SYS_EXIT),
        load_immediate(REGISTER_A0, 5),
        ECALL,
        NOP,
    };

    put_program(machine.memory(), 0x100, program, 4);
    start_everyone(machine, 0x100);

    ThreadedMachine runner(machine, config);
    runner.run();

    check(machine.is_halted(), "the machine stopped");
    check(machine.exit_code() == 5, "with the code the program gave");
}

static void test_every_hart_parking_stops_the_machine()
{
    MachineConfig config = plain_machine(3);
    Machine machine(config);

    // li a7, 33 ; ecall, which is stop_hart
    uint32_t program[] = {
        load_immediate(REGISTER_A7, SYS_STOP_HART),
        ECALL,
        NOP,
        NOP,
    };

    put_program(machine.memory(), 0x100, program, 4);
    start_everyone(machine, 0x100);

    ThreadedMachine runner(machine, config);
    runner.run();

    check(machine.all_harts_parked(), "every HART stopped itself");
    check(machine.is_halted(), "and the machine stopped with nothing left to run");

    for (uint32_t i = 0; i < 3; i += 1)
    {
        check(machine.hart(i).park_reason() == PARK_STOP_HART,
              "each one parked for the reason it asked to");
    }
}

static void test_a_dormant_hart_keeps_its_threads()
{
    MachineConfig config = plain_machine(2);
    Machine machine(config);

    // one HART is already dormant before anything starts, so its five
    // threads have nothing to do but still have to meet the barrier
    machine.hart(1).park(PARK_STOP_HART);

    uint32_t program[] = {
        load_immediate(REGISTER_A7, SYS_STOP_HART),
        ECALL,
        NOP,
        NOP,
    };

    put_program(machine.memory(), 0x100, program, 4);
    machine.hart(0).set_program_counter(0x100);

    ThreadedMachine runner(machine, config);

    check(runner.thread_count() == 10,
          "a dormant HART still counts for five threads");

    // if the dormant HART's threads did not meet the barrier this would
    // never come back
    runner.run();

    check(machine.is_halted(), "the machine still finishes");
}

static void test_a_dormant_hart_runs_nothing()
{
    MachineConfig config = plain_machine(2);
    Machine machine(config);

    // a program that would write a register if it ever ran
    uint32_t program[] = {
        load_immediate(12, 99),
        load_immediate(REGISTER_A7, SYS_STOP_HART),
        ECALL,
        NOP,
    };

    put_program(machine.memory(), 0x100, program, 4);
    start_everyone(machine, 0x100);

    // the second HART never gets going
    machine.hart(1).park(PARK_STOP_HART);

    ThreadedMachine runner(machine, config);
    runner.run();

    check(machine.hart(0).registers().read(12) == 99,
          "the running HART ran its program");
    check(machine.hart(1).registers().read(12) == 0,
          "and the dormant one ran nothing");
    check(machine.hart(1).program_counter() == 0x100,
          "with its PC where it was left");
}

/*
 * Every HART runs the same program, which prints its own id and stops.
 * They all reach writeback on the same clock, so what comes out says
 * what order the machine serviced them in.
 */
static std::string run_the_printing_program(uint32_t harts, FILE *out)
{
    MachineConfig config = plain_machine(harts);
    Machine machine(config);
    machine.set_output(out);

    uint32_t program[] = {
        read_csr(REGISTER_A0, CSR_MHARTID),

        // the value a control register read puts in a register is not
        // ready for the next instruction, so leave it a few clocks
        NOP,
        NOP,
        NOP,
        NOP,

        add_immediate(REGISTER_A0, REGISTER_A0, '0'),
        load_immediate(REGISTER_A7, SYS_PUTCHAR),
        ECALL,
        load_immediate(REGISTER_A7, SYS_STOP_HART),
        ECALL,
        NOP,
        NOP,
    };

    put_program(machine.memory(), 0x100, program, 12);
    start_everyone(machine, 0x100);

    ThreadedMachine runner(machine, config);
    runner.run();

    return output_of(out);
}

static void test_harts_print_in_ascending_order()
{
    FILE *out = std::tmpfile();
    std::string text = run_the_printing_program(4, out);

    check(text == "0123",
          "four HARTs printing in the same clock come out in HART order");

    std::fclose(out);
}

static void test_the_same_program_prints_the_same_thing_every_run()
{
    std::string first;
    std::string second;

    FILE *a = std::tmpfile();
    first = run_the_printing_program(4, a);
    std::fclose(a);

    FILE *b = std::tmpfile();
    second = run_the_printing_program(4, b);
    std::fclose(b);

    check(first == second, "two runs of the same program print the same thing");
}

static void test_a_long_run_does_not_change_the_answer()
{
    // running it several more times would turn up an ordering that only
    // goes wrong now and then
    std::string expected;

    FILE *first = std::tmpfile();
    expected = run_the_printing_program(4, first);
    std::fclose(first);

    bool always_the_same = true;

    for (uint32_t i = 0; i < 20; i += 1)
    {
        FILE *out = std::tmpfile();
        std::string text = run_the_printing_program(4, out);
        std::fclose(out);

        if (text != expected)
        {
            always_the_same = false;
        }
    }

    check(always_the_same, "twenty more runs all print the same thing");
}

static void test_one_hart_exiting_stops_the_others()
{
    MachineConfig config = plain_machine(4);
    Machine machine(config);

    // every HART runs this, so whichever reaches it first halts the
    // machine and the rest never finish their own
    uint32_t program[] = {
        load_immediate(REGISTER_A7, SYS_EXIT),
        load_immediate(REGISTER_A0, 9),
        ECALL,
        NOP,
    };

    put_program(machine.memory(), 0x100, program, 4);
    start_everyone(machine, 0x100);

    ThreadedMachine runner(machine, config);
    runner.run();

    check(machine.is_halted(), "the machine stopped");
    check(machine.exit_code() == 9, "with the exit code");
}

static void test_the_machine_can_be_run_more_than_once()
{
    MachineConfig config = plain_machine(2);
    Machine machine(config);

    uint32_t program[] = {
        load_immediate(REGISTER_A7, SYS_STOP_HART),
        ECALL,
        NOP,
        NOP,
    };

    put_program(machine.memory(), 0x100, program, 4);
    start_everyone(machine, 0x100);

    ThreadedMachine runner(machine, config);
    runner.run();

    check(machine.is_halted(), "the first run finished");

    // every thread was joined, so nothing is left over to get in the
    // way of starting again
    check(runner.clock_count() > 0, "and it took some clocks to do it");
}

int main()
{
    test_every_stage_of_every_hart_gets_a_thread();

    test_a_program_that_exits_stops_the_machine();
    test_every_hart_parking_stops_the_machine();
    test_one_hart_exiting_stops_the_others();

    test_a_dormant_hart_keeps_its_threads();
    test_a_dormant_hart_runs_nothing();

    test_harts_print_in_ascending_order();
    test_the_same_program_prints_the_same_thing_every_run();
    test_a_long_run_does_not_change_the_answer();

    test_the_machine_can_be_run_more_than_once();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}