/**
 * Name: Philip Marino
 * Date: September 13, 2026
 * Synopsis: Unit tests for the CSRFile class. Verifies that every control
 *           and status register in the specification's table is present at
 *           its documented number, that reads and writes honor each
 *           register's access rules, and that satp is hardwired to zero
 *           when the MMU is turned off.
 */

#include "../src/csr.cpp"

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

static void test_register_numbers()
{
    // The numbers come straight from the specification's CSR table. A
    // wrong number here would leave the machine unable to run the start
    // code, which reads mhartid to sort the HARTs out.
    check(CSR_MHARTID == 0xF14, "mhartid is 0xF14");
    check(CSR_SATP == 0x180, "satp is 0x180");
    check(CSR_TIME == 0xC01, "time is 0xC01");
    check(CSR_TIMEH == 0xC81, "timeh is 0xC81");
    check(CSR_CYCLE == 0xC00, "cycle is 0xC00");
    check(CSR_CYCLEH == 0xC80, "cycleh is 0xC80");
    check(CSR_INSTRET == 0xC02, "instret is 0xC02");
    check(CSR_INSTRETH == 0xC82, "instreth is 0xC82");
}

static void test_all_registers_are_readable()
{
    CSRFile csrs(0, true);
    uint32_t value = 0;

    check(csrs.read(CSR_MHARTID, value), "mhartid is readable");
    check(csrs.read(CSR_SATP, value), "satp is readable");
    check(csrs.read(CSR_TIME, value), "time is readable");
    check(csrs.read(CSR_TIMEH, value), "timeh is readable");
    check(csrs.read(CSR_CYCLE, value), "cycle is readable");
    check(csrs.read(CSR_CYCLEH, value), "cycleh is readable");
    check(csrs.read(CSR_INSTRET, value), "instret is readable");
    check(csrs.read(CSR_INSTRETH, value), "instreth is readable");
}

static void test_unimplemented_register()
{
    CSRFile csrs(0, true);
    uint32_t value = 0x12345678;

    check(!csrs.read(0x000, value), "an unimplemented number is not readable");
    check(!csrs.read(0xFFF, value), "the highest number is not readable");
    check(!csrs.write(0x300, 1), "an unimplemented number is not writable");

    check(value == 0x12345678, "a rejected read does not disturb the destination");
}

static void test_mhartid_reports_the_hart()
{
    uint32_t value = 0;

    CSRFile hart0(0, true);
    check(hart0.read(CSR_MHARTID, value) && value == 0, "hart 0 reports mhartid 0");

    CSRFile hart3(3, true);
    check(hart3.read(CSR_MHARTID, value) && value == 3, "hart 3 reports mhartid 3");

    CSRFile hart15(15, true);
    check(hart15.read(CSR_MHARTID, value) && value == 15, "hart 15 reports mhartid 15");
}

static void test_mhartid_is_read_only()
{
    CSRFile csrs(2, true);
    uint32_t value = 0;

    csrs.write(CSR_MHARTID, 0xFFFFFFFF);

    check(csrs.read(CSR_MHARTID, value) && value == 2,
          "a write to mhartid is discarded");
}

static void test_counters_are_read_only()
{
    CSRFile csrs(0, true);
    uint32_t value = 0;

    csrs.write(CSR_CYCLE, 0xFFFFFFFF);
    check(csrs.read(CSR_CYCLE, value) && value == 0, "a write to cycle is discarded");

    csrs.write(CSR_CYCLEH, 0xFFFFFFFF);
    check(csrs.read(CSR_CYCLEH, value) && value == 0, "a write to cycleh is discarded");

    csrs.write(CSR_INSTRET, 0xFFFFFFFF);
    check(csrs.read(CSR_INSTRET, value) && value == 0, "a write to instret is discarded");

    csrs.write(CSR_INSTRETH, 0xFFFFFFFF);
    check(csrs.read(CSR_INSTRETH, value) && value == 0, "a write to instreth is discarded");
}

static void test_time_is_read_only()
{
    CSRFile csrs(0, true);
    uint32_t before = 0;
    uint32_t after = 0;

    csrs.read(CSR_TIME, before);
    csrs.write(CSR_TIME, 0);
    csrs.read(CSR_TIME, after);

    // The clock may tick between the two reads, so the test is that the
    // write did not force the value to zero rather than that it is equal.
    check(after != 0 || before == 0, "a write to time is discarded");
}

static void test_write_to_read_only_is_not_an_error()
{
    CSRFile csrs(0, true);

    // A write to a read-only register is silently dropped, the same way a
    // write to x0 is. It names a register that exists, so it is not a
    // failed access.
    check(csrs.write(CSR_MHARTID, 1), "writing mhartid reports success");
    check(csrs.write(CSR_CYCLE, 1), "writing cycle reports success");
}

static void test_satp_starts_cleared()
{
    uint32_t value = 0xFFFFFFFF;

    CSRFile with_mmu(0, true);
    check(with_mmu.read(CSR_SATP, value) && value == 0,
          "satp starts at zero with the MMU on");

    value = 0xFFFFFFFF;

    CSRFile without_mmu(0, false);
    check(without_mmu.read(CSR_SATP, value) && value == 0,
          "satp starts at zero with the MMU off");
}

static void test_satp_is_writable_with_the_mmu_on()
{
    CSRFile csrs(0, true);
    uint32_t value = 0;

    csrs.write(CSR_SATP, 0x80000123);

    check(csrs.read(CSR_SATP, value) && value == 0x80000123,
          "satp holds what was written to it");

    csrs.write(CSR_SATP, 0);
    check(csrs.read(CSR_SATP, value) && value == 0, "satp can be cleared again");
}

static void test_satp_is_hardwired_with_the_mmu_off()
{
    CSRFile csrs(0, false);
    uint32_t value = 0;

    csrs.write(CSR_SATP, 0x80000123);
    check(csrs.read(CSR_SATP, value) && value == 0,
          "a write to satp is discarded with the MMU off");

    csrs.write(CSR_SATP, 0xFFFFFFFF);
    check(csrs.read(CSR_SATP, value) && value == 0,
          "satp stays at zero no matter what is written");

    check(csrs.write(CSR_SATP, 1),
          "writing satp with the MMU off reports success");
}

static void test_counters_start_at_zero()
{
    CSRFile csrs(0, true);
    uint32_t value = 0xFFFFFFFF;

    check(csrs.read(CSR_CYCLE, value) && value == 0, "the cycle counter starts at zero");

    value = 0xFFFFFFFF;
    check(csrs.read(CSR_CYCLEH, value) && value == 0, "its high half starts at zero");

    value = 0xFFFFFFFF;
    check(csrs.read(CSR_INSTRET, value) && value == 0, "the instruction counter starts at zero");

    value = 0xFFFFFFFF;
    check(csrs.read(CSR_INSTRETH, value) && value == 0, "its high half starts at zero");
}

static void test_time_is_a_unix_clock()
{
    CSRFile csrs(0, true);
    uint32_t low = 0;
    uint32_t high = 0;

    csrs.read(CSR_TIME, low);
    csrs.read(CSR_TIMEH, high);

    uint64_t whole = (static_cast<uint64_t>(high) << 32) | low;

    // Any plausible run of this machine is well after 2020 and well
    // before 2100, which is enough to show the clock is real seconds
    // since the epoch rather than a counter starting at zero.
    check(whole > 1577836800ULL, "the time clock is past the year 2020");
    check(whole < 4102444800ULL, "the time clock is before the year 2100");
}

static void test_harts_have_their_own_registers()
{
    CSRFile hart0(0, true);
    CSRFile hart1(1, true);
    uint32_t value = 0;

    hart0.write(CSR_SATP, 0x80000111);
    hart1.write(CSR_SATP, 0x80000222);

    check(hart0.read(CSR_SATP, value) && value == 0x80000111, "one HART's satp is its own");
    check(hart1.read(CSR_SATP, value) && value == 0x80000222, "another HART's satp is separate");
}

int main()
{
    test_register_numbers();
    test_all_registers_are_readable();
    test_unimplemented_register();
    test_mhartid_reports_the_hart();
    test_mhartid_is_read_only();
    test_counters_are_read_only();
    test_time_is_read_only();
    test_write_to_read_only_is_not_an_error();
    test_satp_starts_cleared();
    test_satp_is_writable_with_the_mmu_on();
    test_satp_is_hardwired_with_the_mmu_off();
    test_counters_start_at_zero();
    test_time_is_a_unix_clock();
    test_harts_have_their_own_registers();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}