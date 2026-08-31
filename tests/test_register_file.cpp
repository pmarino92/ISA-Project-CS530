/**
 * Name: Philip Marino
 * Date: August 26, 2026
 * Synopsis: Unit tests for the RegisterFile class. Verifies that all
 *           thirty-two registers hold and return 32-bit values, that x0
 *           reads as zero and discards writes, and that the registers of
 *           one HART are independent of another's.
 */

#include "../src/register_file.cpp"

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

static void test_initial_state()
{
    RegisterFile regs;

    bool all_zero = true;
    for (uint32_t i = 0; i < 32; i += 1)
    {
        if (regs.read(i) != 0)
        {
            all_zero = false;
        }
    }

    check(all_zero, "every register starts at zero");
}

static void test_write_then_read()
{
    RegisterFile regs;

    regs.write(1, 0xDEADBEEF);
    check(regs.read(1) == 0xDEADBEEF, "a value written to x1 reads back");

    regs.write(31, 0x12345678);
    check(regs.read(31) == 0x12345678, "a value written to x31 reads back");
}

static void test_all_registers_are_independent()
{
    RegisterFile regs;

    // Give every writable register a distinct value.
    for (uint32_t i = 1; i < 32; i += 1)
    {
        regs.write(i, i * 0x11111111);
    }

    bool all_match = true;
    for (uint32_t i = 1; i < 32; i += 1)
    {
        if (regs.read(i) != i * 0x11111111)
        {
            all_match = false;
        }
    }

    check(all_match, "writing one register does not disturb the others");
}

static void test_full_width()
{
    RegisterFile regs;

    regs.write(5, 0xFFFFFFFF);
    check(regs.read(5) == 0xFFFFFFFF, "registers hold all 32 bits set");

    regs.write(5, 0x80000000);
    check(regs.read(5) == 0x80000000, "the top bit is preserved");
}

static void test_overwrite()
{
    RegisterFile regs;

    regs.write(7, 111);
    regs.write(7, 222);
    check(regs.read(7) == 222, "a second write replaces the first");
}

static void test_x0_reads_zero()
{
    RegisterFile regs;
    check(regs.read(0) == 0, "x0 reads as zero before any write");
}

static void test_x0_discards_writes()
{
    RegisterFile regs;

    regs.write(0, 0xFFFFFFFF);
    check(regs.read(0) == 0, "x0 still reads zero after writing all ones");

    regs.write(0, 1);
    check(regs.read(0) == 0, "x0 still reads zero after writing one");
}

static void test_x0_write_does_not_touch_other_registers()
{
    RegisterFile regs;

    regs.write(1, 0xAAAAAAAA);
    regs.write(0, 0xBBBBBBBB);

    check(regs.read(0) == 0, "writing x0 leaves x0 at zero");
    check(regs.read(1) == 0xAAAAAAAA, "writing x0 does not disturb x1");
}

static void test_harts_are_independent()
{
    RegisterFile hart0;
    RegisterFile hart1;

    hart0.write(10, 0x11111111);
    hart1.write(10, 0x22222222);

    check(hart0.read(10) == 0x11111111, "one HART's x10 is its own");
    check(hart1.read(10) == 0x22222222, "another HART's x10 is separate");
}

int main()
{
    test_initial_state();
    test_write_then_read();
    test_all_registers_are_independent();
    test_full_width();
    test_overwrite();
    test_x0_reads_zero();
    test_x0_discards_writes();
    test_x0_write_does_not_touch_other_registers();
    test_harts_are_independent();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}