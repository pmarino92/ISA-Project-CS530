/**
 * Name: Philip Marino
 * Date: August 25, 2026
 * Synopsis: Unit tests for the RAM class. Verifies that a RAM allocates
 *           exactly the requested number of bytes with no rounding, padding,
 *           or minimum size, including the zero-size edge case.
 */

#include "../src/ram.cpp"

#include <cstddef>
#include <cstdint>
#include <iostream>

static int failures = 0;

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

int main()
{
    test_exact_size();
    test_zero_size();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}