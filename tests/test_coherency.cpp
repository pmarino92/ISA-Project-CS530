/**
 * Name: Philip Marino
 * Date: November 13, 2026
 * Synopsis: Unit tests for cache coherency. Covers the MESI states a line
 *           moves through when two HARTs share an address: a read landing
 *           exclusive when nobody else has it and shared when somebody
 *           does, a write invalidating every other copy, a modified line
 *           being written back when another HART needs it, and the whole
 *           thing turning off with -cC none.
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

// a two HART machine with one cache level each, which is where snooping
// happens, and no translation to keep addresses simple
static MachineConfig shared_machine(CoherencyProtocol protocol)
{
    MachineConfig config;
    config.memory_size = 4096;
    config.hart_count = 2;
    config.cache_levels = 1;
    config.coherency = protocol;
    config.mmu_enabled = false;

    // write back, so a modified line stays in cache until somebody needs it
    config.l1_cache.type = CACHE_DIRECT_MAPPED;
    config.l1_cache.size = 256;
    config.l1_cache.block_exponent = 4;
    config.l1_cache.write_policy = WRITE_BACK;
    config.l1_cache.eviction_policy = EVICT_LRU;

    return config;
}

// reads through a HART's seam, throwing away the latency
static uint32_t read_from(Hart &hart, uint32_t address)
{
    uint32_t value = 0;
    uint32_t latency = 0;

    hart.memory_seam().read(address, 4, ACCESS_LOAD, value, latency);

    return value;
}

// and writes through it
static void write_from(Hart &hart, uint32_t address, uint32_t value)
{
    uint32_t latency = 0;

    hart.memory_seam().write(address, 4, ACCESS_STORE, value, latency);
}

static void test_the_bus_knows_about_every_hart()
{
    MachineConfig config = shared_machine(COHERENCY_SNOOP);
    Machine machine(config);

    check(machine.coherency_bus().enabled(), "snooping is on");
    check(machine.coherency_bus().attached_count() == 2,
          "both HARTs' level one caches are on the bus");
}

static void test_a_lone_read_lands_exclusive()
{
    MachineConfig config = shared_machine(COHERENCY_SNOOP);
    Machine machine(config);

    machine.memory().write(0x200, 4, 0x1234);

    read_from(machine.hart(0), 0x200);

    check(machine.hart(0).level_one()->state_of(0x200) == LINE_EXCLUSIVE,
          "the only copy of a line is exclusive");
}

static void test_a_second_read_makes_both_shared()
{
    MachineConfig config = shared_machine(COHERENCY_SNOOP);
    Machine machine(config);

    machine.memory().write(0x200, 4, 0x1234);

    read_from(machine.hart(0), 0x200);
    read_from(machine.hart(1), 0x200);

    check(machine.hart(0).level_one()->state_of(0x200) == LINE_SHARED,
          "the first HART gives up its exclusive claim");
    check(machine.hart(1).level_one()->state_of(0x200) == LINE_SHARED,
          "and the second takes a shared copy");
}

static void test_both_harts_read_the_same_value()
{
    MachineConfig config = shared_machine(COHERENCY_SNOOP);
    Machine machine(config);

    machine.memory().write(0x200, 4, 0xABCD);

    uint32_t first = read_from(machine.hart(0), 0x200);
    uint32_t second = read_from(machine.hart(1), 0x200);

    check(first == 0xABCD, "the first HART reads what is in memory");
    check(second == 0xABCD, "and so does the second");
}

static void test_a_write_lands_modified()
{
    MachineConfig config = shared_machine(COHERENCY_SNOOP);
    Machine machine(config);

    machine.memory().write(0x200, 4, 0x1234);

    write_from(machine.hart(0), 0x200, 0x5678);

    check(machine.hart(0).level_one()->state_of(0x200) == LINE_MODIFIED,
          "a written line is modified");
}

static void test_a_write_invalidates_the_other_copy()
{
    MachineConfig config = shared_machine(COHERENCY_SNOOP);
    Machine machine(config);

    machine.memory().write(0x200, 4, 0x1234);

    // both HARTs end up holding it
    read_from(machine.hart(0), 0x200);
    read_from(machine.hart(1), 0x200);

    // then one writes
    write_from(machine.hart(0), 0x200, 0x5678);

    check(machine.hart(0).level_one()->state_of(0x200) == LINE_MODIFIED,
          "the writer holds the only valid copy");
    check(machine.hart(1).level_one()->state_of(0x200) == LINE_INVALID,
          "and the other copy is gone");
}

static void test_a_stale_read_does_not_happen()
{
    MachineConfig config = shared_machine(COHERENCY_SNOOP);
    Machine machine(config);

    machine.memory().write(0x200, 4, 0x1111);

    // the second HART reads the old value and holds onto it
    read_from(machine.hart(1), 0x200);

    // the first HART writes a new one
    write_from(machine.hart(0), 0x200, 0x2222);

    // the second HART reading again must see the new value, not the copy
    // it was holding
    uint32_t value = read_from(machine.hart(1), 0x200);

    check(value == 0x2222, "a read after another HART's write sees the new value");
}

static void test_a_modified_line_is_written_back_when_shared()
{
    MachineConfig config = shared_machine(COHERENCY_SNOOP);
    Machine machine(config);

    machine.memory().write(0x200, 4, 0x1111);

    // the first HART writes, so its copy is newer than memory
    write_from(machine.hart(0), 0x200, 0x2222);

    uint32_t before = 0;
    machine.memory().read(0x200, 4, before);
    check(before == 0x1111, "memory has not seen the write yet");

    // the second HART reading forces the newer bytes out
    uint32_t value = read_from(machine.hart(1), 0x200);

    check(value == 0x2222, "the reader gets the newer bytes");
    check(machine.hart(0).level_one()->state_of(0x200) == LINE_SHARED,
          "and the writer drops to shared");
}

static void test_a_write_after_a_write_moves_the_line()
{
    MachineConfig config = shared_machine(COHERENCY_SNOOP);
    Machine machine(config);

    machine.memory().write(0x200, 4, 0x1111);

    write_from(machine.hart(0), 0x200, 0x2222);
    write_from(machine.hart(1), 0x200, 0x3333);

    check(machine.hart(1).level_one()->state_of(0x200) == LINE_MODIFIED,
          "the second writer ends up holding it");
    check(machine.hart(0).level_one()->state_of(0x200) == LINE_INVALID,
          "and the first gives it up");

    uint32_t value = read_from(machine.hart(1), 0x200);
    check(value == 0x3333, "with the newest value");
}

static void test_different_lines_do_not_interfere()
{
    MachineConfig config = shared_machine(COHERENCY_SNOOP);
    Machine machine(config);

    machine.memory().write(0x200, 4, 0x1111);
    machine.memory().write(0x300, 4, 0x2222);

    read_from(machine.hart(0), 0x200);
    write_from(machine.hart(1), 0x300, 0x3333);

    check(machine.hart(0).level_one()->state_of(0x200) == LINE_EXCLUSIVE,
          "a write to one line leaves another alone");
}

static void test_a_hart_keeps_reading_its_own_line()
{
    MachineConfig config = shared_machine(COHERENCY_SNOOP);
    Machine machine(config);

    machine.memory().write(0x200, 4, 0x1234);

    read_from(machine.hart(0), 0x200);
    read_from(machine.hart(0), 0x200);
    read_from(machine.hart(0), 0x200);

    check(machine.hart(0).level_one()->state_of(0x200) == LINE_EXCLUSIVE,
          "reading your own line again does not make it shared");
}

static void test_coherency_can_be_turned_off()
{
    MachineConfig config = shared_machine(COHERENCY_NONE);
    Machine machine(config);

    check(!machine.coherency_bus().enabled(), "the bus is off");

    machine.memory().write(0x200, 4, 0x1111);

    read_from(machine.hart(0), 0x200);
    read_from(machine.hart(1), 0x200);

    // with nothing keeping them in step, both keep claiming an exclusive
    // copy
    check(machine.hart(0).level_one()->state_of(0x200) == LINE_EXCLUSIVE,
          "nobody is told to give up a copy");
    check(machine.hart(1).level_one()->state_of(0x200) == LINE_EXCLUSIVE,
          "so both think they are the only one");
}

static void test_a_write_is_not_seen_without_coherency()
{
    MachineConfig config = shared_machine(COHERENCY_NONE);
    Machine machine(config);

    machine.memory().write(0x200, 4, 0x1111);

    // the second HART takes a copy
    read_from(machine.hart(1), 0x200);

    // the first writes a new value
    write_from(machine.hart(0), 0x200, 0x2222);

    // with no bus the second HART keeps reading its old copy, which is
    // what -cC none means
    uint32_t value = read_from(machine.hart(1), 0x200);

    check(value == 0x1111, "without coherency a HART keeps its stale copy");
}

static void test_directory_mode_keeps_the_same_states()
{
    MachineConfig config = shared_machine(COHERENCY_DIRECTORY);
    Machine machine(config);

    check(machine.coherency_bus().enabled(), "a directory is still coherency");

    machine.memory().write(0x200, 4, 0x1111);

    read_from(machine.hart(0), 0x200);
    read_from(machine.hart(1), 0x200);

    check(machine.hart(0).level_one()->state_of(0x200) == LINE_SHARED,
          "a shared read is shared either way");

    write_from(machine.hart(0), 0x200, 0x2222);

    check(machine.hart(1).level_one()->state_of(0x200) == LINE_INVALID,
          "and a write still invalidates the other copy");
}

static void test_four_harts_share_a_line()
{
    MachineConfig config = shared_machine(COHERENCY_SNOOP);
    config.hart_count = 4;

    Machine machine(config);

    machine.memory().write(0x200, 4, 0x1111);

    for (uint32_t i = 0; i < 4; i += 1)
    {
        read_from(machine.hart(i), 0x200);
    }

    for (uint32_t i = 0; i < 4; i += 1)
    {
        check(machine.hart(i).level_one()->state_of(0x200) == LINE_SHARED,
              "every HART that read the line holds it shared");
    }

    // one writes, and the other three lose it
    write_from(machine.hart(2), 0x200, 0x2222);

    check(machine.hart(2).level_one()->state_of(0x200) == LINE_MODIFIED,
          "the writer holds the only copy");

    check(machine.hart(0).level_one()->state_of(0x200) == LINE_INVALID,
          "the first HART's copy is gone");
    check(machine.hart(1).level_one()->state_of(0x200) == LINE_INVALID,
          "and the second's");
    check(machine.hart(3).level_one()->state_of(0x200) == LINE_INVALID,
          "and the fourth's");
}

static void test_a_line_nobody_touched_is_invalid()
{
    MachineConfig config = shared_machine(COHERENCY_SNOOP);
    Machine machine(config);

    check(machine.hart(0).level_one()->state_of(0x200) == LINE_INVALID,
          "an address nothing has read is invalid");
}

// two levels per HART, so each one has a private level 2 behind the
// level 1 that sits on the bus
static MachineConfig two_level_machine(CoherencyProtocol protocol)
{
    MachineConfig config = shared_machine(protocol);
    config.cache_levels = 2;
    config.l2_cache = config.l1_cache;
    config.l2_cache.size = 1024;
    config.l2_cache.block_exponent = 5;

    return config;
}

static void test_a_private_level_two_is_not_stale(CoherencyProtocol protocol,
                                                  const char *label)
{
    Machine machine(two_level_machine(protocol));

    machine.memory().write(0x100, 4, 11);

    read_from(machine.hart(0), 0x100);
    write_from(machine.hart(1), 0x100, 22);

    check(read_from(machine.hart(0), 0x100) == 22, label);
}

static void test_a_write_through_line_is_clean()
{
    MachineConfig config = shared_machine(COHERENCY_SNOOP);
    config.l1_cache.write_policy = WRITE_THROUGH;
    Machine machine(config);

    write_from(machine.hart(0), 0x40, 5);

    check(machine.hart(0).level_one()->state_of(0x40) == LINE_EXCLUSIVE,
          "a write through line is the only copy but is not dirty");
    check(read_from(machine.hart(1), 0x40) == 5,
          "and the other HART still reads the new value");
}

static void test_the_directory_tracks_sharers()
{
    MachineConfig config = shared_machine(COHERENCY_DIRECTORY);
    config.hart_count = 3;
    Machine machine(config);
    CoherencyBus &bus = machine.coherency_bus();
    Cache *first = machine.hart(0).level_one();

    check(bus.uses_directory(), "-cC dir uses the directory");

    read_from(machine.hart(0), 0x80);
    read_from(machine.hart(1), 0x80);
    check(bus.directory_sharers(first, 0x80) == 2,
          "the directory lists both readers");

    write_from(machine.hart(2), 0x80, 9);
    check(bus.directory_sharers(first, 0x80) == 1,
          "a write leaves only the writer listed");
    check(read_from(machine.hart(0), 0x80) == 9,
          "and the readers it invalidated see the new value");
}

static void test_a_snoop_bus_keeps_no_directory()
{
    Machine machine(shared_machine(COHERENCY_SNOOP));
    Cache *first = machine.hart(0).level_one();

    read_from(machine.hart(0), 0x80);
    check(machine.coherency_bus().directory_sharers(first, 0x80) == 0,
          "a snoop bus broadcasts instead of keeping a directory");
}

int main()
{
    test_the_bus_knows_about_every_hart();

    test_a_lone_read_lands_exclusive();
    test_a_second_read_makes_both_shared();
    test_both_harts_read_the_same_value();
    test_a_hart_keeps_reading_its_own_line();
    test_a_line_nobody_touched_is_invalid();

    test_a_write_lands_modified();
    test_a_write_invalidates_the_other_copy();
    test_a_stale_read_does_not_happen();
    test_a_modified_line_is_written_back_when_shared();
    test_a_write_after_a_write_moves_the_line();
    test_different_lines_do_not_interfere();

    test_four_harts_share_a_line();

    test_coherency_can_be_turned_off();
    test_a_write_is_not_seen_without_coherency();
    test_directory_mode_keeps_the_same_states();

    test_a_private_level_two_is_not_stale(COHERENCY_SNOOP,
        "a private level 2 does not hand back a stale copy");
    test_a_private_level_two_is_not_stale(COHERENCY_DIRECTORY,
        "nor with a directory");
    test_a_write_through_line_is_clean();
    test_the_directory_tracks_sharers();
    test_a_snoop_bus_keeps_no_directory();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}