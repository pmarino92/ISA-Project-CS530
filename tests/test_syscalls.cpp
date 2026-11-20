/**
 * Name: Philip Marino
 * Date: November 20, 2026
 * Synopsis: Unit tests for the system call interface. Covers the ABI
 *           (number in a7, arguments in a0 through a6, answer in a0),
 *           every supported call, the value an unknown call returns, and
 *           each of the HART management edge cases the writeup calls out.
 */

#include "../src/pipeline.cpp"

#include <cstdint>
#include <cstdio>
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

// the ECALL instruction, which is SYSTEM with everything else zero
static const uint32_t ECALL_INSTRUCTION = 0x00000073;

// a machine with a few HARTs, no cache and no translation, so a test
// only has to think about the system call itself
static MachineConfig plain_machine(uint32_t harts)
{
    MachineConfig config;
    config.memory_size = 8192;
    config.hart_count = harts;
    config.cache_levels = 0;
    config.mmu_enabled = false;

    return config;
}

static void load_latch(PipelineLatch &latch, const Instruction &in)
{
    latch.write(in);
    latch.swap();
}

/*
 * Runs one ECALL through a HART's writeback stage, the way the machine
 * would: the rising edge notices the call, the machine services it, and
 * the falling edge commits whatever is left to commit.
 */
static void call(Machine &machine, uint32_t hart_index)
{
    Instruction in;
    in.inst = ECALL_INSTRUCTION;

    PipelineLatch from_memory;
    load_latch(from_memory, in);

    WritebackStage writeback(machine, hart_index);

    writeback.rising(from_memory);
    writeback.service_syscall();
    writeback.falling();
}

// puts the call number and its arguments where the ABI says they go
static void set_call(Hart &hart, uint32_t number)
{
    hart.registers().write(REGISTER_A7, number);
}

static uint32_t returned(Hart &hart)
{
    return hart.registers().read(REGISTER_A0);
}

static void test_an_unknown_call_is_rejected()
{
    MachineConfig config = plain_machine(1);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    set_call(hart, 0x99);
    call(machine, 0);

    check(returned(hart) == SYSCALL_UNKNOWN,
          "a call number nobody recognizes comes back as 0xdeadbeef");
}

static void test_the_number_comes_from_a7()
{
    MachineConfig config = plain_machine(1);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    // the stop_hart number put anywhere but a7 must not run stop_hart
    hart.registers().write(REGISTER_A0, SYS_STOP_HART);
    hart.registers().write(REGISTER_A1, SYS_STOP_HART);
    set_call(hart, 0x99);

    call(machine, 0);

    check(!hart.is_parked(), "a number in the wrong register does nothing");
    check(returned(hart) == SYSCALL_UNKNOWN, "and the call is still unknown");
}

static void test_exit_halts_the_machine()
{
    MachineConfig config = plain_machine(1);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    check(!machine.is_halted(), "the machine is running to start");

    set_call(hart, SYS_EXIT);
    hart.registers().write(REGISTER_A0, 7);

    call(machine, 0);

    check(machine.is_halted(), "exit halts the machine");
    check(machine.exit_code() == 7, "with the code the program gave in a0");
}

static void test_exit_from_one_hart_stops_everything()
{
    MachineConfig config = plain_machine(4);
    Machine machine(config);

    set_call(machine.hart(2), SYS_EXIT);
    machine.hart(2).registers().write(REGISTER_A0, 3);

    call(machine, 2);

    check(machine.is_halted(), "any HART calling exit halts the whole machine");
    check(machine.exit_code() == 3, "with its exit code");
}

static void test_putchar_writes_to_the_output()
{
    MachineConfig config = plain_machine(1);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    // send output to a file so the test can read it back
    FILE *out = std::tmpfile();
    machine.set_output(out);

    set_call(hart, SYS_PUTCHAR);
    hart.registers().write(REGISTER_A0, 'A');

    call(machine, 0);

    std::fflush(out);
    std::rewind(out);

    int written = std::fgetc(out);
    check(written == 'A', "putchar writes the character in a0");

    std::fclose(out);
}

static void test_putchar_only_uses_the_low_byte()
{
    MachineConfig config = plain_machine(1);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    FILE *out = std::tmpfile();
    machine.set_output(out);

    set_call(hart, SYS_PUTCHAR);
    hart.registers().write(REGISTER_A0, 0xFFFFFF42);

    call(machine, 0);

    std::fflush(out);
    std::rewind(out);

    int written = std::fgetc(out);
    check(written == 0x42, "the bits above the low byte are ignored");

    std::fclose(out);
}

static void test_several_characters_come_out_in_order()
{
    MachineConfig config = plain_machine(1);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    FILE *out = std::tmpfile();
    machine.set_output(out);

    const char *word = "hi!";

    for (uint32_t i = 0; i < 3; i += 1)
    {
        set_call(hart, SYS_PUTCHAR);
        hart.registers().write(REGISTER_A0, static_cast<uint32_t>(word[i]));
        call(machine, 0);
    }

    std::fflush(out);
    std::rewind(out);

    char buffer[4] = {0, 0, 0, 0};
    std::fread(buffer, 1, 3, out);

    check(buffer[0] == 'h' && buffer[1] == 'i' && buffer[2] == '!',
          "characters come out in the order they were written");

    std::fclose(out);
}

static void test_hart_status_of_a_running_hart()
{
    MachineConfig config = plain_machine(2);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    set_call(hart, SYS_HART_STATUS);
    hart.registers().write(REGISTER_A0, 1);

    call(machine, 0);

    check(returned(hart) == PARK_RUNNING, "a running HART reports zero");
}

static void test_hart_status_of_a_parked_hart()
{
    MachineConfig config = plain_machine(2);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.hart(1).park(PARK_LOAD_PAGE_FAULT);

    set_call(hart, SYS_HART_STATUS);
    hart.registers().write(REGISTER_A0, 1);

    call(machine, 0);

    check(returned(hart) == PARK_LOAD_PAGE_FAULT, "a parked HART reports why");
}

static void test_hart_status_of_a_hart_that_does_not_exist()
{
    MachineConfig config = plain_machine(2);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    set_call(hart, SYS_HART_STATUS);
    hart.registers().write(REGISTER_A0, 9);

    call(machine, 0);

    check(returned(hart) == 0xFFFFFFFF, "a HART that does not exist reports -1");
}

static void test_stop_hart_parks_the_caller()
{
    MachineConfig config = plain_machine(2);
    Machine machine(config);
    Hart &hart = machine.hart(1);

    set_call(hart, SYS_STOP_HART);
    call(machine, 1);

    check(hart.is_parked(), "stop_hart parks the HART that called it");
    check(hart.park_reason() == PARK_STOP_HART, "with the stop_hart reason");
    check(!machine.hart(0).is_parked(), "and leaves the other HART alone");
}

static void test_start_hart_wakes_a_parked_hart()
{
    MachineConfig config = plain_machine(2);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.hart(1).park(PARK_STOP_HART);

    set_call(hart, SYS_START_HART);
    hart.registers().write(REGISTER_A0, 1);
    hart.registers().write(REGISTER_A1, 0);
    hart.registers().write(REGISTER_A2, 0x400);
    hart.registers().write(REGISTER_A3, 0xBEEF);

    call(machine, 0);

    check(returned(hart) == 1, "start_hart reports that the HART starts");
    check(machine.hart(1).has_pending_start(),
          "and the request is waiting for the end of the clock");

    // the target's own pipeline is what applies it
    machine.hart(1).apply_pending_start();

    check(!machine.hart(1).is_parked(), "the HART is running afterward");
    check(machine.hart(1).program_counter() == 0x400, "at the PC it was given");
    check(machine.hart(1).registers().read(REGISTER_A3) == 0xBEEF,
          "with the argument in a3");
}

static void test_start_hart_sets_satp()
{
    MachineConfig config = plain_machine(2);
    config.mmu_enabled = true;

    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.hart(1).park(PARK_STOP_HART);

    set_call(hart, SYS_START_HART);
    hart.registers().write(REGISTER_A0, 1);
    hart.registers().write(REGISTER_A1, 0x80000123);
    hart.registers().write(REGISTER_A2, 0x400);
    hart.registers().write(REGISTER_A3, 0);

    call(machine, 0);
    machine.hart(1).apply_pending_start();

    uint32_t satp = 0;
    machine.hart(1).control_registers().read(CSR_SATP, satp);

    check(satp == 0x80000123, "the satp value in a1 is applied to the target");
}

static void test_satp_stays_zero_with_the_mmu_off()
{
    MachineConfig config = plain_machine(2);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.hart(1).park(PARK_STOP_HART);

    set_call(hart, SYS_START_HART);
    hart.registers().write(REGISTER_A0, 1);
    hart.registers().write(REGISTER_A1, 0x80000123);
    hart.registers().write(REGISTER_A2, 0x400);
    hart.registers().write(REGISTER_A3, 0);

    call(machine, 0);
    machine.hart(1).apply_pending_start();

    uint32_t satp = 0;
    machine.hart(1).control_registers().read(CSR_SATP, satp);

    check(satp == 0, "a machine with no MMU keeps satp at zero");
}

static void test_start_hart_on_a_running_hart_is_an_error()
{
    MachineConfig config = plain_machine(2);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.hart(1).set_program_counter(0x100);

    set_call(hart, SYS_START_HART);
    hart.registers().write(REGISTER_A0, 1);
    hart.registers().write(REGISTER_A2, 0x400);

    call(machine, 0);

    check(returned(hart) == 0, "starting a running HART reports an error");
    check(!machine.hart(1).has_pending_start(), "and the request is ignored");
    check(machine.hart(1).program_counter() == 0x100,
          "so the running HART is left where it was");
}

static void test_start_hart_with_too_large_an_id_is_an_error()
{
    MachineConfig config = plain_machine(2);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    set_call(hart, SYS_START_HART);
    hart.registers().write(REGISTER_A0, 2);
    hart.registers().write(REGISTER_A2, 0x400);

    call(machine, 0);

    check(returned(hart) == 0, "a HART id past the last one is an error");
}

static void test_start_hart_with_a_negative_id_is_an_error()
{
    MachineConfig config = plain_machine(2);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    set_call(hart, SYS_START_HART);
    hart.registers().write(REGISTER_A0, 0xFFFFFFFF); // -1
    hart.registers().write(REGISTER_A2, 0x400);

    call(machine, 0);

    check(returned(hart) == 0, "a negative HART id is an error");
}

static void test_a_stopped_hart_can_be_restarted()
{
    MachineConfig config = plain_machine(2);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    // the HART stops itself first
    set_call(machine.hart(1), SYS_STOP_HART);
    call(machine, 1);

    check(machine.hart(1).is_parked(), "the HART stopped");

    // then somebody starts it again somewhere else
    set_call(hart, SYS_START_HART);
    hart.registers().write(REGISTER_A0, 1);
    hart.registers().write(REGISTER_A1, 0);
    hart.registers().write(REGISTER_A2, 0x800);
    hart.registers().write(REGISTER_A3, 0);

    call(machine, 0);
    machine.hart(1).apply_pending_start();

    check(returned(hart) == 1, "starting a stopped HART works");
    check(!machine.hart(1).is_parked(), "and it is running again");
    check(machine.hart(1).program_counter() == 0x800,
          "at the new PC rather than the old one");
    check(machine.hart(1).park_reason() == PARK_RUNNING,
          "with its reason cleared");
}

static void test_a_hart_can_stop_itself_and_be_restarted()
{
    MachineConfig config = plain_machine(1);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    set_call(hart, SYS_STOP_HART);
    call(machine, 0);

    check(hart.is_parked(), "a HART may stop itself");

    // with one HART there is nobody else to start it, but the state is
    // the same as any other dormant HART
    hart.request_start(0x900, 0, 0);
    hart.apply_pending_start();

    check(!hart.is_parked(), "and it can be brought back");
    check(hart.program_counter() == 0x900, "at a new PC");
}

static void test_stopping_every_hart_leaves_nothing_running()
{
    MachineConfig config = plain_machine(3);
    Machine machine(config);

    check(!machine.all_harts_parked(), "something is running to start");

    for (uint32_t i = 0; i < 3; i += 1)
    {
        set_call(machine.hart(i), SYS_STOP_HART);
        call(machine, i);
    }

    check(machine.all_harts_parked(), "once every HART stops nothing is left");
}

static void test_a_syscall_does_not_also_commit_a_result()
{
    MachineConfig config = plain_machine(1);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    set_call(hart, SYS_HART_STATUS);
    hart.registers().write(REGISTER_A0, 0);

    // an ECALL arrives with whatever the ALU worked out in result, and
    // that must not land on top of the answer the call wrote
    Instruction in;
    in.inst = ECALL_INSTRUCTION;
    in.rd = REGISTER_A0;
    in.result = 0x12345678;

    PipelineLatch from_memory;
    load_latch(from_memory, in);

    WritebackStage writeback(machine, 0);
    writeback.rising(from_memory);
    writeback.service_syscall();
    writeback.falling();

    check(returned(hart) == PARK_RUNNING,
          "the call's answer survives the usual register commit");
    check(returned(hart) != 0x12345678, "rather than the ALU result");
}

static void test_a_call_does_nothing_until_it_is_serviced()
{
    MachineConfig config = plain_machine(1);
    Machine machine(config);
    Hart &hart = machine.hart(0);

    set_call(hart, SYS_STOP_HART);

    Instruction in;
    in.inst = ECALL_INSTRUCTION;

    PipelineLatch from_memory;
    load_latch(from_memory, in);

    WritebackStage writeback(machine, 0);
    writeback.rising(from_memory);

    // the rising edge only notices the call. it has to wait so that
    // several HARTs reaching writeback together are serviced in order
    check(!hart.is_parked(), "the rising edge does not run the call");

    writeback.service_syscall();

    check(hart.is_parked(), "and servicing it does");
}

int main()
{
    test_an_unknown_call_is_rejected();
    test_the_number_comes_from_a7();
    test_a_syscall_does_not_also_commit_a_result();
    test_a_call_does_nothing_until_it_is_serviced();

    test_exit_halts_the_machine();
    test_exit_from_one_hart_stops_everything();

    test_putchar_writes_to_the_output();
    test_putchar_only_uses_the_low_byte();
    test_several_characters_come_out_in_order();

    test_hart_status_of_a_running_hart();
    test_hart_status_of_a_parked_hart();
    test_hart_status_of_a_hart_that_does_not_exist();

    test_stop_hart_parks_the_caller();
    test_start_hart_wakes_a_parked_hart();
    test_start_hart_sets_satp();
    test_satp_stays_zero_with_the_mmu_off();

    test_start_hart_on_a_running_hart_is_an_error();
    test_start_hart_with_too_large_an_id_is_an_error();
    test_start_hart_with_a_negative_id_is_an_error();
    test_a_stopped_hart_can_be_restarted();
    test_a_hart_can_stop_itself_and_be_restarted();
    test_stopping_every_hart_leaves_nothing_running();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}