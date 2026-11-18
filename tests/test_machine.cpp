/**
 * Name: Philip Marino
 * Date: September 13, 2026
 * Synopsis: Unit tests for the machine core. Verifies that a Machine is
 *           built entirely from a MachineConfig, that each HART owns its
 *           own registers, program counter, and control and status
 *           registers, that the program counter cannot be reached through
 *           the register file, and that memory is shared across HARTs.
 */

#include "../src/machine.cpp"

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

static void test_built_from_config()
{
    MachineConfig config;
    config.memory_size = 4096;
    config.hart_count = 2;

    Machine machine(config);

    check(machine.memory().size() == 4096, "memory is sized by the configuration");
    check(machine.hart_count() == 2, "the HART count comes from the configuration");
}

static void test_hart_count_range()
{
    MachineConfig one;
    one.hart_count = 1;
    Machine single(one);
    check(single.hart_count() == 1, "a machine can have one HART");

    MachineConfig sixteen;
    sixteen.hart_count = 16;
    Machine many(sixteen);
    check(many.hart_count() == 16, "a machine can have sixteen HARTs");
}

static void test_each_hart_knows_its_id()
{
    MachineConfig config;
    config.hart_count = 4;

    Machine machine(config);

    bool ids_match = true;
    for (uint32_t i = 0; i < machine.hart_count(); i += 1)
    {
        if (machine.hart(i).hart_id() != i)
        {
            ids_match = false;
        }
    }

    check(ids_match, "each HART is numbered by its index");
}

static void test_mhartid_matches_the_hart()
{
    MachineConfig config;
    config.hart_count = 4;

    Machine machine(config);
    uint32_t value = 0;

    bool all_match = true;
    for (uint32_t i = 0; i < machine.hart_count(); i += 1)
    {
        machine.hart(i).control_registers().read(CSR_MHARTID, value);
        if (value != i)
        {
            all_match = false;
        }
    }

    check(all_match, "each HART reports its own index through mhartid");
}

static void test_program_counter_starts_at_zero()
{
    MachineConfig config;
    config.hart_count = 2;

    Machine machine(config);

    check(machine.hart(0).program_counter() == 0, "the program counter starts at zero");
    check(machine.hart(1).program_counter() == 0, "every HART starts the same way");
}

static void test_program_counter_advances_by_four()
{
    MachineConfig config;
    config.hart_count = 1;

    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.advance_program_counter();
    check(hart.program_counter() == 4, "the counter advances one instruction");

    hart.advance_program_counter();
    check(hart.program_counter() == 8, "and again for the next");
}

static void test_program_counter_can_be_set()
{
    MachineConfig config;
    config.hart_count = 1;

    Machine machine(config);
    Hart &hart = machine.hart(0);

    // A jump or branch sends the counter somewhere other than the next
    // instruction, which is what setting it directly stands in for.
    hart.set_program_counter(0x10054);
    check(hart.program_counter() == 0x10054, "the counter can be set outright");

    hart.advance_program_counter();
    check(hart.program_counter() == 0x10058, "it advances from wherever it was set");
}

static void test_program_counter_is_not_a_register()
{
    MachineConfig config;
    config.hart_count = 1;

    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.set_program_counter(0xDEADBEEF);

    // The register file addresses x0 through x31 and nothing else, so no
    // index can reach the program counter.
    bool found = false;
    for (uint32_t i = 0; i < 32; i += 1)
    {
        if (hart.registers().read(i) == 0xDEADBEEF)
        {
            found = true;
        }
    }

    check(!found, "the program counter is not reachable through the register file");
}

static void test_harts_have_their_own_program_counters()
{
    MachineConfig config;
    config.hart_count = 3;

    Machine machine(config);

    machine.hart(0).set_program_counter(0x1000);
    machine.hart(1).set_program_counter(0x2000);
    machine.hart(2).set_program_counter(0x3000);

    check(machine.hart(0).program_counter() == 0x1000, "the first HART keeps its counter");
    check(machine.hart(1).program_counter() == 0x2000, "the second keeps its own");
    check(machine.hart(2).program_counter() == 0x3000, "the third keeps its own");
}

static void test_harts_have_their_own_registers()
{
    MachineConfig config;
    config.hart_count = 2;

    Machine machine(config);

    machine.hart(0).registers().write(5, 0x11111111);
    machine.hart(1).registers().write(5, 0x22222222);

    check(machine.hart(0).registers().read(5) == 0x11111111, "one HART's x5 is its own");
    check(machine.hart(1).registers().read(5) == 0x22222222, "another HART's x5 is separate");
}

static void test_harts_share_memory()
{
    MachineConfig config;
    config.memory_size = 4096;
    config.hart_count = 2;

    Machine machine(config);
    uint32_t value = 0;

    // Memory is the one thing every HART sees, since it is owned by the
    // machine rather than by any HART.
    machine.hart(0).memory().write(64, 4, 0xCAFEBABE);

    check(machine.hart(1).memory().read(64, 4, value) && value == 0xCAFEBABE,
          "a write by one HART is seen by another");

    check(machine.memory().read(64, 4, value) && value == 0xCAFEBABE,
          "the machine sees the same memory its HARTs do");
}

static void test_satp_follows_the_mmu_switch()
{
    MachineConfig on;
    on.hart_count = 1;
    on.mmu_enabled = true;

    Machine with_mmu(on);
    uint32_t value = 0;

    with_mmu.hart(0).control_registers().write(CSR_SATP, 0x80000123);
    with_mmu.hart(0).control_registers().read(CSR_SATP, value);
    check(value == 0x80000123, "satp is writable when the machine has its MMU on");

    MachineConfig off;
    off.hart_count = 1;
    off.mmu_enabled = false;

    Machine without_mmu(off);

    without_mmu.hart(0).control_registers().write(CSR_SATP, 0x80000123);
    without_mmu.hart(0).control_registers().read(CSR_SATP, value);
    check(value == 0, "satp is hardwired to zero when the machine has its MMU off");
}

static void test_every_hart_gets_the_mmu_setting()
{
    MachineConfig config;
    config.hart_count = 4;
    config.mmu_enabled = false;

    Machine machine(config);
    uint32_t value = 0;

    bool all_hardwired = true;
    for (uint32_t i = 0; i < machine.hart_count(); i += 1)
    {
        machine.hart(i).control_registers().write(CSR_SATP, 0xFFFFFFFF);
        machine.hart(i).control_registers().read(CSR_SATP, value);
        if (value != 0)
        {
            all_hardwired = false;
        }
    }

    check(all_hardwired, "the MMU switch reaches every HART");
}

static void test_x0_is_enforced_through_the_hart()
{
    MachineConfig config;
    config.hart_count = 1;

    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(0, 0xFFFFFFFF);

    check(hart.registers().read(0) == 0, "x0 stays zero when reached through a HART");
}

static void test_a_hart_starts_running()
{
    MachineConfig config;
    config.hart_count = 1;

    Machine machine(config);

    check(!machine.hart(0).is_parked(), "a HART starts out running");
    check(machine.hart(0).park_reason() == PARK_RUNNING, "with no reason to be parked");
}

static void test_parking_records_the_reason()
{
    MachineConfig config;
    config.hart_count = 1;

    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.park(PARK_LOAD_PAGE_FAULT);

    check(hart.is_parked(), "a parked HART reports that it is parked");
    check(hart.park_reason() == PARK_LOAD_PAGE_FAULT, "and why");
}

static void test_the_first_reason_sticks()
{
    MachineConfig config;
    config.hart_count = 1;

    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.park(PARK_ILLEGAL_INSTRUCTION);
    hart.park(PARK_ACCESS_FAULT);

    check(hart.park_reason() == PARK_ILLEGAL_INSTRUCTION,
          "a second reason does not replace the first");
}

static void test_unparking_clears_the_reason()
{
    MachineConfig config;
    config.hart_count = 1;

    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.park(PARK_ACCESS_FAULT);
    hart.unpark();

    check(!hart.is_parked(), "an unparked HART is running again");
    check(hart.park_reason() == PARK_RUNNING, "with its reason cleared");
}

static void test_harts_park_independently()
{
    MachineConfig config;
    config.hart_count = 2;

    Machine machine(config);

    machine.hart(0).park(PARK_ACCESS_FAULT);

    check(machine.hart(0).is_parked(), "one HART parks");
    check(!machine.hart(1).is_parked(), "the other keeps running");
}

static void test_the_park_reasons_match_the_table()
{
    // these are what hart_status reports, so the numbers matter
    check(PARK_RUNNING == 0, "running is 0");
    check(PARK_STOP_HART == 1, "stop_hart is 1");
    check(PARK_STORE_PAGE_FAULT == 2, "a store page fault is 2");
    check(PARK_LOAD_PAGE_FAULT == 3, "a load page fault is 3");
    check(PARK_FETCH_PAGE_FAULT == 4, "a fetch page fault is 4");
    check(PARK_ILLEGAL_INSTRUCTION == 5, "an illegal instruction is 5");
    check(PARK_ACCESS_FAULT == 6, "an access fault is 6");
}

int main()
{
    test_built_from_config();
    test_hart_count_range();
    test_each_hart_knows_its_id();
    test_mhartid_matches_the_hart();
    test_program_counter_starts_at_zero();
    test_program_counter_advances_by_four();
    test_program_counter_can_be_set();
    test_program_counter_is_not_a_register();
    test_harts_have_their_own_program_counters();
    test_harts_have_their_own_registers();
    test_harts_share_memory();
    test_satp_follows_the_mmu_switch();
    test_every_hart_gets_the_mmu_setting();
    test_x0_is_enforced_through_the_hart();
    test_a_hart_starts_running();
    test_parking_records_the_reason();
    test_the_first_reason_sticks();
    test_unparking_clears_the_reason();
    test_harts_park_independently();
    test_the_park_reasons_match_the_table();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}