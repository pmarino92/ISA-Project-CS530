/**
 * Name: Philip Marino
 * Date: November 13, 2026
 * Synopsis: Unit tests for the memory stage. Covers stores at all three
 *           widths, loads with sign and zero extension, the result field
 *           being overwritten by a load, instructions that touch no
 *           memory passing through, the atomics, faults parking the HART,
 *           and an access that takes more than one cycle holding the
 *           stage until it is done.
 */

#include "../src/memory_stage.cpp"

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

// a one HART machine with no cache, so an access finishes in one go and
// most tests do not have to think about latency
static MachineConfig simple_machine()
{
    MachineConfig config;
    config.memory_size = 4096;
    config.hart_count = 1;
    config.cache_levels = 0;
    config.mmu_enabled = false;

    return config;
}

// the same machine with one cache level, for the tests about waiting
static MachineConfig cached_machine()
{
    MachineConfig config;
    config.memory_size = 4096;
    config.hart_count = 1;
    config.cache_levels = 1;
    config.mmu_enabled = false;

    return config;
}

static void load_latch(PipelineLatch &latch, const Instruction &in)
{
    latch.write(in);
    latch.swap();
}

// a load instruction as decode and execute would have left it
static Instruction make_load(uint32_t funct3, uint8_t size, uint32_t address)
{
    Instruction in;
    in.inst = (funct3 << 12) | OPCODE_LOAD;
    in.memop = static_cast<uint8_t>(MEMOP_LOAD | size);
    in.result = address;
    in.rd = 7;

    return in;
}

// a store, with the value in disp the way decode puts it there
static Instruction make_store(uint32_t funct3, uint8_t size,
                              uint32_t address, uint32_t value)
{
    Instruction in;
    in.inst = (funct3 << 12) | OPCODE_STORE;
    in.memop = static_cast<uint8_t>(MEMOP_STORE | size);
    in.result = address;
    in.disp = value;

    return in;
}

// an atomic, with the address in result and the operand in disp
static Instruction make_atomic(uint32_t funct5, uint32_t address, uint32_t operand)
{
    Instruction in;
    in.inst = (funct5 << 27) | (F3_AMO_WORD << 12) | OPCODE_AMO;
    in.result = address;
    in.disp = operand;
    in.rd = 7;

    return in;
}

// runs one instruction through the stage, clocking it until the access
// finishes, and hands back what came out
static Instruction run_stage(Hart &hart, const Instruction &in, bool &faulted)
{
    PipelineLatch from_execute;
    load_latch(from_execute, in);

    PipelineLatch to_writeback;
    MemoryStage stage(hart);

    // the first clock starts the access, and any after that are the
    // stage waiting for it
    stage.rising(from_execute);
    stage.falling(to_writeback);
    to_writeback.swap();

    uint32_t guard = 0;

    while (stage.busy() && guard < 1000)
    {
        stage.rising(from_execute);
        stage.falling(to_writeback);
        to_writeback.swap();
        guard += 1;
    }

    faulted = stage.had_fault();
    return to_writeback.read();
}

static void test_word_store()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    bool faulted = false;
    run_stage(hart, make_store(F3_WORD, MEMOP_WORD, 0x100, 0xDEADBEEF), faulted);

    uint32_t value = 0;
    machine.memory().read(0x100, 4, value);

    check(!faulted, "a word store works");
    check(value == 0xDEADBEEF, "and the whole word lands in memory");
}

static void test_halfword_store()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    // put a marker down so the test can tell what got overwritten
    machine.memory().write(0x100, 4, 0xFFFFFFFF);

    bool faulted = false;
    run_stage(hart, make_store(F3_HALFWORD, MEMOP_HALFWORD, 0x100, 0x1234), faulted);

    uint32_t value = 0;
    machine.memory().read(0x100, 4, value);

    check(value == 0xFFFF1234, "a halfword store only touches two bytes");
}

static void test_byte_store()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.memory().write(0x100, 4, 0xFFFFFFFF);

    bool faulted = false;
    run_stage(hart, make_store(F3_BYTE, MEMOP_BYTE, 0x100, 0xAB), faulted);

    uint32_t value = 0;
    machine.memory().read(0x100, 4, value);

    check(value == 0xFFFFFFAB, "a byte store only touches one byte");
}

static void test_a_store_only_writes_the_low_bytes()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.memory().write(0x100, 4, 0);

    // the value has more bits than the access width, and the extra ones
    // must not reach memory
    bool faulted = false;
    run_stage(hart, make_store(F3_BYTE, MEMOP_BYTE, 0x100, 0xFFFFFF99), faulted);

    uint32_t value = 0;
    machine.memory().read(0x100, 4, value);

    check(value == 0x99, "only the low byte of the value is stored");
}

static void test_word_load()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.memory().write(0x200, 4, 0x12345678);

    bool faulted = false;
    Instruction out = run_stage(hart, make_load(F3_WORD, MEMOP_WORD, 0x200), faulted);

    check(!faulted, "a word load works");
    check(out.result == 0x12345678, "and the loaded value overwrites result");
}

static void test_load_overwrites_the_address()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.memory().write(0x200, 4, 0xAAAAAAAA);

    bool faulted = false;
    Instruction out = run_stage(hart, make_load(F3_WORD, MEMOP_WORD, 0x200), faulted);

    // result held the address on the way in and holds the value on the
    // way out, since writeback is what puts it in a register
    check(out.result != 0x200, "the address is gone from result");
    check(out.result == 0xAAAAAAAA, "replaced by what was in memory");
}

static void test_signed_byte_load()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.memory().write(0x200, 1, 0xFF);

    bool faulted = false;
    Instruction out = run_stage(hart, make_load(F3_BYTE, MEMOP_BYTE, 0x200), faulted);

    check(out.result == 0xFFFFFFFF, "lb sign extends a negative byte");

    machine.memory().write(0x204, 1, 0x7F);
    out = run_stage(hart, make_load(F3_BYTE, MEMOP_BYTE, 0x204), faulted);

    check(out.result == 0x7F, "and leaves a positive one alone");
}

static void test_unsigned_byte_load()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.memory().write(0x200, 1, 0xFF);

    bool faulted = false;
    Instruction out = run_stage(hart, make_load(F3_BYTE_UNSIGNED, MEMOP_BYTE, 0x200), faulted);

    check(out.result == 0xFF, "lbu fills the rest with zeros");
}

static void test_signed_halfword_load()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.memory().write(0x200, 2, 0xFFFE);

    bool faulted = false;
    Instruction out = run_stage(hart, make_load(F3_HALFWORD, MEMOP_HALFWORD, 0x200), faulted);

    check(out.result == 0xFFFFFFFE, "lh sign extends a negative halfword");

    machine.memory().write(0x204, 2, 0x7FFF);
    out = run_stage(hart, make_load(F3_HALFWORD, MEMOP_HALFWORD, 0x204), faulted);

    check(out.result == 0x7FFF, "and leaves a positive one alone");
}

static void test_unsigned_halfword_load()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.memory().write(0x200, 2, 0x8000);

    bool faulted = false;
    Instruction out = run_stage(hart, make_load(F3_HALF_UNSIGNED, MEMOP_HALFWORD, 0x200), faulted);

    check(out.result == 0x8000, "lhu fills the rest with zeros");
}

static void test_a_load_only_reads_its_width()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.memory().write(0x200, 4, 0xAABBCCDD);

    bool faulted = false;

    Instruction byte_out = run_stage(hart, make_load(F3_BYTE_UNSIGNED, MEMOP_BYTE, 0x200), faulted);
    check(byte_out.result == 0xDD, "a byte load reads one byte");

    Instruction half_out = run_stage(hart, make_load(F3_HALF_UNSIGNED, MEMOP_HALFWORD, 0x200), faulted);
    check(half_out.result == 0xCCDD, "a halfword load reads two");
}

static void test_a_load_is_little_endian()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    // laid down one byte at a time
    machine.memory().write(0x200, 1, 0x11);
    machine.memory().write(0x201, 1, 0x22);
    machine.memory().write(0x202, 1, 0x33);
    machine.memory().write(0x203, 1, 0x44);

    bool faulted = false;
    Instruction out = run_stage(hart, make_load(F3_WORD, MEMOP_WORD, 0x200), faulted);

    check(out.result == 0x44332211, "the byte at the address is the least significant");
}

static void test_a_non_memory_instruction_passes_through()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    // an add, which touches no memory
    Instruction in;
    in.inst = (F3_ADD_SUB << 12) | (7 << 7) | OPCODE_OP;
    in.memop = MEMOP_NONE;
    in.result = 42;
    in.rd = 7;

    bool faulted = false;
    Instruction out = run_stage(hart, in, faulted);

    check(!faulted, "an add does not fault");
    check(out.result == 42, "and its result is left alone");
    check(out.rd == 7, "along with everything else");
}

static void test_a_non_memory_instruction_never_waits()
{
    MachineConfig config = cached_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    Instruction in;
    in.inst = (F3_ADD_SUB << 12) | (7 << 7) | OPCODE_OP;
    in.memop = MEMOP_NONE;
    in.result = 42;
    in.rd = 7;

    PipelineLatch from_execute;
    load_latch(from_execute, in);

    PipelineLatch to_writeback;
    MemoryStage stage(hart);

    stage.rising(from_execute);

    check(!stage.busy(), "an instruction that touches no memory is done right away");
}

static void test_a_bubble_passes_through()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    Instruction bubble;

    bool faulted = false;
    Instruction out = run_stage(hart, bubble, faulted);

    check(!faulted, "a NOP does not fault");
    check(out.inst == NOP_INSTRUCTION, "and comes out the other side unchanged");
}

static void test_an_out_of_bounds_store_parks_the_hart()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    bool faulted = false;
    run_stage(hart, make_store(F3_WORD, MEMOP_WORD, 0x5000, 0xFF), faulted);

    check(faulted, "a store past the end of memory faults");
    check(hart.is_parked(), "and parks the HART");
    check(hart.park_reason() == PARK_ACCESS_FAULT, "with an access fault");
}

static void test_an_out_of_bounds_load_parks_the_hart()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    bool faulted = false;
    run_stage(hart, make_load(F3_WORD, MEMOP_WORD, 0x5000), faulted);

    check(faulted, "a load past the end of memory faults");
    check(hart.is_parked(), "and parks the HART");
    check(hart.park_reason() == PARK_ACCESS_FAULT, "with an access fault");
}

static void test_a_load_page_fault_parks_with_its_own_reason()
{
    MachineConfig config = simple_machine();
    config.memory_size = 1 << 20;
    config.mmu_enabled = true;

    Machine machine(config);
    Hart &hart = machine.hart(0);

    // clear a page table and point satp at it, so nothing is mapped
    for (uint32_t i = 0; i < 4096; i += 4)
    {
        machine.memory().write(0x1000 + i, 4, 0);
    }

    hart.control_registers().write(CSR_SATP, SATP_MODE_BIT | (0x1000 >> PAGE_SHIFT));

    bool faulted = false;
    run_stage(hart, make_load(F3_WORD, MEMOP_WORD, 0x8000), faulted);

    check(faulted, "an unmapped load faults");
    check(hart.park_reason() == PARK_LOAD_PAGE_FAULT, "with a load page fault");
}

static void test_a_store_page_fault_parks_with_its_own_reason()
{
    MachineConfig config = simple_machine();
    config.memory_size = 1 << 20;
    config.mmu_enabled = true;

    Machine machine(config);
    Hart &hart = machine.hart(0);

    for (uint32_t i = 0; i < 4096; i += 4)
    {
        machine.memory().write(0x1000 + i, 4, 0);
    }

    hart.control_registers().write(CSR_SATP, SATP_MODE_BIT | (0x1000 >> PAGE_SHIFT));

    bool faulted = false;
    run_stage(hart, make_store(F3_WORD, MEMOP_WORD, 0x8000, 0xFF), faulted);

    check(faulted, "an unmapped store faults");
    check(hart.park_reason() == PARK_STORE_PAGE_FAULT, "with a store page fault");
}

static void test_an_access_holds_the_stage_until_it_finishes()
{
    MachineConfig config = cached_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.memory().write(0x200, 4, 0x12345678);

    PipelineLatch from_execute;
    load_latch(from_execute, make_load(F3_WORD, MEMOP_WORD, 0x200));

    PipelineLatch to_writeback;
    MemoryStage stage(hart);

    // a cold load misses the cache and goes to memory, which takes more
    // than one cycle
    stage.rising(from_execute);
    check(stage.busy(), "a cold access is not done in one clock");

    uint32_t clocks = 0;

    while (stage.busy() && clocks < 1000)
    {
        stage.rising(from_execute);
        clocks += 1;
    }

    check(clocks > 0, "it took more clocks to finish");
    check(!stage.busy(), "and then the stage is free");
}

static void test_nothing_reaches_writeback_while_waiting()
{
    MachineConfig config = cached_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.memory().write(0x200, 4, 0x12345678);

    PipelineLatch from_execute;
    load_latch(from_execute, make_load(F3_WORD, MEMOP_WORD, 0x200));

    PipelineLatch to_writeback;
    MemoryStage stage(hart);

    stage.rising(from_execute);
    stage.falling(to_writeback);
    to_writeback.swap();

    check(to_writeback.read().inst == NOP_INSTRUCTION,
          "a NOP goes to writeback while the access is still running");
}

static void test_a_warm_access_is_quicker()
{
    MachineConfig config = cached_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.memory().write(0x200, 4, 0x12345678);

    bool faulted = false;

    // the first access pulls the line into the cache
    run_stage(hart, make_load(F3_WORD, MEMOP_WORD, 0x200), faulted);

    PipelineLatch from_execute;
    load_latch(from_execute, make_load(F3_WORD, MEMOP_WORD, 0x200));

    PipelineLatch to_writeback;
    MemoryStage stage(hart);

    stage.rising(from_execute);

    check(!stage.busy(), "a second access to the same line finishes right away");
}

static void test_amoadd()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.memory().write(0x300, 4, 100);

    bool faulted = false;
    Instruction out = run_stage(hart, make_atomic(F5_AMOADD, 0x300, 5), faulted);

    uint32_t value = 0;
    machine.memory().read(0x300, 4, value);

    check(value == 105, "the sum is written back to memory");
    check(out.result == 100, "and the old value comes back as the result");
}

static void test_amoswap()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.memory().write(0x300, 4, 0xAAAA);

    bool faulted = false;
    Instruction out = run_stage(hart, make_atomic(F5_AMOSWAP, 0x300, 0xBBBB), faulted);

    uint32_t value = 0;
    machine.memory().read(0x300, 4, value);

    check(value == 0xBBBB, "the operand replaces what was there");
    check(out.result == 0xAAAA, "and the old value comes back");
}

static void test_bitwise_atomics()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    bool faulted = false;
    uint32_t value = 0;

    machine.memory().write(0x300, 4, 0xF0F0F0F0);
    run_stage(hart, make_atomic(F5_AMOAND, 0x300, 0xFF00FF00), faulted);
    machine.memory().read(0x300, 4, value);
    check(value == 0xF000F000, "amoand");

    machine.memory().write(0x300, 4, 0xF0F0F0F0);
    run_stage(hart, make_atomic(F5_AMOOR, 0x300, 0x0F0F0F0F), faulted);
    machine.memory().read(0x300, 4, value);
    check(value == 0xFFFFFFFF, "amoor");

    machine.memory().write(0x300, 4, 0xFFFFFFFF);
    run_stage(hart, make_atomic(F5_AMOXOR, 0x300, 0x0F0F0F0F), faulted);
    machine.memory().read(0x300, 4, value);
    check(value == 0xF0F0F0F0, "amoxor");
}

static void test_signed_min_and_max()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    bool faulted = false;
    uint32_t value = 0;

    // -1 against 1, read as signed
    machine.memory().write(0x300, 4, 0xFFFFFFFF);
    run_stage(hart, make_atomic(F5_AMOMIN, 0x300, 1), faulted);
    machine.memory().read(0x300, 4, value);
    check(value == 0xFFFFFFFF, "amomin keeps the smaller signed value");

    machine.memory().write(0x300, 4, 0xFFFFFFFF);
    run_stage(hart, make_atomic(F5_AMOMAX, 0x300, 1), faulted);
    machine.memory().read(0x300, 4, value);
    check(value == 1, "amomax keeps the larger signed value");
}

static void test_unsigned_min_and_max()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    bool faulted = false;
    uint32_t value = 0;

    // the same pair read as unsigned goes the other way
    machine.memory().write(0x300, 4, 0xFFFFFFFF);
    run_stage(hart, make_atomic(F5_AMOMINU, 0x300, 1), faulted);
    machine.memory().read(0x300, 4, value);
    check(value == 1, "amominu sees all ones as large");

    machine.memory().write(0x300, 4, 0xFFFFFFFF);
    run_stage(hart, make_atomic(F5_AMOMAXU, 0x300, 1), faulted);
    machine.memory().read(0x300, 4, value);
    check(value == 0xFFFFFFFF, "and amomaxu keeps it");
}

static void test_load_reserved_and_store_conditional()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    machine.memory().write(0x300, 4, 0x1234);

    bool faulted = false;
    Instruction out = run_stage(hart, make_atomic(F5_LR, 0x300, 0), faulted);

    check(out.result == 0x1234, "lr reads the word");

    uint32_t value = 0;
    machine.memory().read(0x300, 4, value);
    check(value == 0x1234, "and does not change it");

    out = run_stage(hart, make_atomic(F5_SC, 0x300, 0x5678), faulted);
    machine.memory().read(0x300, 4, value);

    check(value == 0x5678, "sc writes its value");
    check(out.result == 0, "and reports that it worked");
}

static void test_an_out_of_bounds_atomic_parks_the_hart()
{
    MachineConfig config = simple_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    bool faulted = false;
    run_stage(hart, make_atomic(F5_AMOADD, 0x5000, 1), faulted);

    check(faulted, "an atomic past the end of memory faults");
    check(hart.is_parked(), "and parks the HART");
}

// SFENCE.VMA with rs1 and rs2 both x0, which flushes every translation
static Instruction make_sfence()
{
    Instruction in;
    in.inst = (F7_SFENCE_VMA << 25) | OPCODE_SYSTEM;

    return in;
}

static void test_sfence_flushes_the_tlb()
{
    MachineConfig config = simple_machine();
    config.memory_size = 1 << 16;
    config.mmu_enabled = true;
    config.tlb_slots = 4;
    Machine machine(config);
    Hart &hart = machine.hart(0);
    RAM &memory = machine.memory();

    for (uint32_t i = 0; i < 8192; i += 4)
    {
        memory.write(0x1000 + i, 4, 0);
    }

    // virtual page 5 maps to physical page 9, through a root at 0x1000
    // and a leaf table at 0x2000
    memory.write(0x1000, 4, ((0x2000 >> 12) << 10) | PTE_VALID);
    memory.write(0x2000 + 5 * 4, 4, (0x9u << 10) | PTE_VALID | PTE_READ);
    hart.control_registers().write(CSR_SATP, SATP_MODE_BIT | (0x1000 >> 12));

    uint32_t physical = 0;
    uint32_t latency = 0;
    hart.translator().translate(0x5000, ACCESS_LOAD, physical, latency);

    // with the leaf gone only the TLB still knows the mapping
    memory.write(0x2000 + 5 * 4, 4, 0);
    check(hart.translator().translate(0x5000, ACCESS_LOAD, physical, latency) ==
              TRANSLATE_OK,
          "before SFENCE.VMA the TLB still has the translation");

    bool faulted = false;
    run_stage(hart, make_sfence(), faulted);

    check(hart.translator().translate(0x5000, ACCESS_LOAD, physical, latency) ==
              TRANSLATE_PAGE_FAULT,
          "after SFENCE.VMA the walk runs again and finds nothing");
}

int main()
{
    test_word_store();
    test_halfword_store();
    test_byte_store();
    test_a_store_only_writes_the_low_bytes();

    test_word_load();
    test_load_overwrites_the_address();
    test_signed_byte_load();
    test_unsigned_byte_load();
    test_signed_halfword_load();
    test_unsigned_halfword_load();
    test_a_load_only_reads_its_width();
    test_a_load_is_little_endian();

    test_a_non_memory_instruction_passes_through();
    test_a_non_memory_instruction_never_waits();
    test_a_bubble_passes_through();

    test_an_out_of_bounds_store_parks_the_hart();
    test_an_out_of_bounds_load_parks_the_hart();
    test_a_load_page_fault_parks_with_its_own_reason();
    test_a_store_page_fault_parks_with_its_own_reason();

    test_an_access_holds_the_stage_until_it_finishes();
    test_nothing_reaches_writeback_while_waiting();
    test_a_warm_access_is_quicker();

    test_amoadd();
    test_amoswap();
    test_bitwise_atomics();
    test_signed_min_and_max();
    test_unsigned_min_and_max();
    test_load_reserved_and_store_conditional();
    test_an_out_of_bounds_atomic_parks_the_hart();
    test_sfence_flushes_the_tlb();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}