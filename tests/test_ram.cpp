/**
 * Name: Philip Marino
 * Date: September 11, 2026
 * Synopsis: Unit tests for the RAM class. Verifies that a RAM allocates
 *           exactly the requested number of bytes, that the physical
 *           address indexes the byte at that offset, that multi-byte
 *           accesses are assembled little-endian, and that out-of-bounds
 *           and bad-size accesses are rejected without touching memory.
 *           The allocation is uninitialized by design, so no test reads a
 *           byte it has not written first; neighbor checks seed known
 *           values rather than assuming zeros.
 */

#include "../src/ram.cpp"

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

// Fills a range with a known byte so a test can tell a deliberate write
// apart from whatever the uninitialized allocation happened to hold.
static void seed(RAM &ram, uint32_t address, uint32_t length, uint8_t filler)
{
    for (uint32_t i = 0; i < length; i += 1)
    {
        ram.write(address + i, 1, filler);
    }
}

static void test_exact_size()
{
    RAM small(1000);
    check(small.size() == 1000, "1000 bytes allocates exactly 1000");

    RAM odd(1234567);
    check(odd.size() == 1234567, "1234567 bytes allocates exactly 1234567");

    RAM one_meg(1048576);
    check(one_meg.size() == 1048576, "1M allocates 1048576 bytes");
}

static void test_zero_size()
{
    RAM empty(0);
    check(empty.size() == 0, "zero size is allowed and reports 0");
}

static void test_byte_access()
{
    RAM ram(1024);
    uint32_t value = 0;

    check(ram.write(0, 1, 0xAB), "a byte write at address 0 succeeds");
    check(ram.read(0, 1, value) && value == 0xAB, "the byte reads back");
}

static void test_address_indexes_its_own_byte()
{
    RAM ram(1024);
    uint32_t value = 0;

    // Seed the neighbors so their values are known, then confirm writing
    // address 0x1F touches that byte and nothing around it.
    seed(ram, 30, 3, 0x55);

    ram.write(31, 1, 0xCD);

    check(ram.read(31, 1, value) && value == 0xCD, "address 0x1F holds its own byte");
    check(ram.read(30, 1, value) && value == 0x55, "the byte before it is untouched");
    check(ram.read(32, 1, value) && value == 0x55, "the byte after it is untouched");
}

static void test_byte_write_masks_to_one_byte()
{
    RAM ram(1024);
    uint32_t value = 0;

    seed(ram, 10, 2, 0x55);

    ram.write(10, 1, 0xFFFFFFAB);

    check(ram.read(10, 1, value) && value == 0xAB, "only the low byte is stored");
    check(ram.read(11, 1, value) && value == 0x55, "the next byte is not disturbed");
}

static void test_halfword_is_little_endian()
{
    RAM ram(1024);
    uint32_t value = 0;

    ram.write(0, 2, 0x1234);

    check(ram.read(0, 1, value) && value == 0x34, "the low byte lands first");
    check(ram.read(1, 1, value) && value == 0x12, "the high byte lands second");
    check(ram.read(0, 2, value) && value == 0x1234, "the halfword reads back whole");
}

static void test_word_is_little_endian()
{
    RAM ram(1024);
    uint32_t value = 0;

    ram.write(0, 4, 0xDEADBEEF);

    check(ram.read(0, 1, value) && value == 0xEF, "byte 0 is the least significant");
    check(ram.read(1, 1, value) && value == 0xBE, "byte 1 is next");
    check(ram.read(2, 1, value) && value == 0xAD, "byte 2 is next");
    check(ram.read(3, 1, value) && value == 0xDE, "byte 3 is the most significant");
    check(ram.read(0, 4, value) && value == 0xDEADBEEF, "the word reads back whole");
}

static void test_bytes_assemble_into_larger_reads()
{
    RAM ram(1024);
    uint32_t value = 0;

    ram.write(0, 1, 0x78);
    ram.write(1, 1, 0x56);
    ram.write(2, 1, 0x34);
    ram.write(3, 1, 0x12);

    check(ram.read(0, 2, value) && value == 0x5678, "two bytes read as a halfword");
    check(ram.read(0, 4, value) && value == 0x12345678, "four bytes read as a word");
}

static void test_unaligned_access()
{
    RAM ram(1024);
    uint32_t value = 0;

    seed(ram, 0, 6, 0x55);

    // RISC-V permits unaligned accesses, so an odd address is legal.
    check(ram.write(1, 4, 0xAABBCCDD), "a word write at an odd address succeeds");
    check(ram.read(1, 4, value) && value == 0xAABBCCDD, "the unaligned word reads back");
    check(ram.read(0, 1, value) && value == 0x55, "the byte before it is untouched");
    check(ram.read(5, 1, value) && value == 0x55, "the byte after it is untouched");
}

static void test_writes_do_not_leak_across_addresses()
{
    RAM ram(1024);
    uint32_t value = 0;

    // Give every byte in a small window a distinct value, then confirm
    // each one reads back as its own.
    for (uint32_t i = 0; i < 16; i += 1)
    {
        ram.write(100 + i, 1, i);
    }

    bool all_match = true;
    for (uint32_t i = 0; i < 16; i += 1)
    {
        if (!ram.read(100 + i, 1, value) || value != i)
        {
            all_match = false;
        }
    }

    check(all_match, "each address keeps the byte written to it");
}

static void test_out_of_bounds_is_rejected()
{
    RAM ram(100);
    uint32_t value = 0;

    check(!ram.read(100, 1, value), "a read one byte past the end is rejected");
    check(!ram.write(100, 1, 0xAB), "a write one byte past the end is rejected");

    check(ram.write(99, 1, 0xAB), "the last byte is writable");
    check(ram.read(99, 1, value) && value == 0xAB, "the last byte is readable");

    // A four byte access needs all four bytes inside the allocation.
    check(!ram.read(97, 4, value), "a word straddling the end is rejected");
    check(ram.write(96, 4, 0x11223344), "a word ending exactly at the end is allowed");
    check(ram.read(96, 4, value) && value == 0x11223344, "that word reads back");
}

static void test_address_wraparound_is_rejected()
{
    RAM ram(1024);
    uint32_t value = 0;

    // Adding the size to an address near the top of the address space
    // would wrap in 32 bits and could look in bounds.
    check(!ram.read(0xFFFFFFFE, 4, value), "a read that would wrap is rejected");
    check(!ram.write(0xFFFFFFFE, 4, 0xAB), "a write that would wrap is rejected");
}

static void test_bad_size_is_rejected()
{
    RAM ram(1024);
    uint32_t value = 0;

    check(!ram.read(0, 0, value), "a zero byte read is rejected");
    check(!ram.read(0, 3, value), "a three byte read is rejected");
    check(!ram.read(0, 8, value), "an eight byte read is rejected");

    check(!ram.write(0, 0, 0xAB), "a zero byte write is rejected");
    check(!ram.write(0, 3, 0xAB), "a three byte write is rejected");
    check(!ram.write(0, 8, 0xAB), "an eight byte write is rejected");
}

static void test_rejected_access_leaves_memory_alone()
{
    RAM ram(100);
    uint32_t value = 0;

    ram.write(96, 4, 0x11223344);

    // This write straddles the end and must not lay down a partial value.
    ram.write(98, 4, 0xFFFFFFFF);

    check(ram.read(96, 4, value) && value == 0x11223344,
          "a rejected write does not partially overwrite memory");
}

static void test_rejected_read_leaves_value_alone()
{
    RAM ram(100);
    uint32_t value = 0x12345678;

    ram.read(500, 4, value);

    check(value == 0x12345678, "a rejected read does not disturb the destination");
}

static void test_every_byte_is_reachable()
{
    RAM ram(256);
    uint32_t value = 0;

    // Walk the whole allocation to confirm the last byte is as reachable
    // as the first, and that nothing is trimmed off either end.
    bool all_writable = true;
    for (uint32_t i = 0; i < 256; i += 1)
    {
        if (!ram.write(i, 1, 0xA5))
        {
            all_writable = false;
        }
    }

    bool all_readable = true;
    for (uint32_t i = 0; i < 256; i += 1)
    {
        if (!ram.read(i, 1, value) || value != 0xA5)
        {
            all_readable = false;
        }
    }

    check(all_writable, "every address in the allocation accepts a write");
    check(all_readable, "every address in the allocation reads back");
}

int main()
{
    test_exact_size();
    test_zero_size();
    test_byte_access();
    test_address_indexes_its_own_byte();
    test_byte_write_masks_to_one_byte();
    test_halfword_is_little_endian();
    test_word_is_little_endian();
    test_bytes_assemble_into_larger_reads();
    test_unaligned_access();
    test_writes_do_not_leak_across_addresses();
    test_out_of_bounds_is_rejected();
    test_address_wraparound_is_rejected();
    test_bad_size_is_rejected();
    test_rejected_access_leaves_memory_alone();
    test_rejected_read_leaves_value_alone();
    test_every_byte_is_reachable();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}