/**
 * Name: Philip Marino
 * Date: August 25, 2026
 * Synopsis: Unit tests for the shared configuration utilities. Verifies the
 *           size-suffix parser against the values named in the project
 *           specification, along with malformed input and overflow cases.
 */

#include "../src/util.cpp"

#include <cstddef>
#include <iostream>
#include <string>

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

static void check_ok(const char *text, std::size_t expected, const char *label)
{
    std::size_t value = 0;
    bool ok = parse_size(text, value);
    check(ok && value == expected, label);
}

static void check_bad(const char *text, const char *label)
{
    std::size_t value = 12345;
    bool ok = parse_size(text, value);
    check(!ok && value == 12345, label);
}

static void test_spec_examples()
{
    check_ok("1234567", 1234567, "1234567 is 1234567 bytes");
    check_ok("1K", 1024, "1K is 1024 bytes");
    check_ok("1M", 1048576, "1M is 1048576 bytes");
    check_ok("1G", 1073741824, "1G is 1073741824 bytes");
}

static void test_no_suffix()
{
    check_ok("0", 0, "zero parses");
    check_ok("1", 1, "one byte parses");
    check_ok("4096", 4096, "plain byte count parses");
}

static void test_lowercase_suffix()
{
    check_ok("1k", 1024, "lowercase k accepted");
    check_ok("2m", 2097152, "lowercase m accepted");
    check_ok("1g", 1073741824, "lowercase g accepted");
}

static void test_multipliers_are_binary()
{
    check_ok("2K", 2048, "K is 1024, not 1000");
    check_ok("512M", 536870912, "M is 1024 squared");
}

static void test_boundaries()
{
    check_ok("4G", 4294967296UL, "4G is exactly the 32-bit address space");
    check_bad("5G", "5G exceeds the address space");
    check_bad("4294967297", "one byte past the address space is rejected");
    check_ok("4294967296", 4294967296UL, "the address space size itself parses");
}

static void test_malformed()
{
    check_bad("", "empty string is rejected");
    check_bad("M", "suffix with no digits is rejected");
    check_bad("K1", "suffix before digits is rejected");
    check_bad("1X", "unknown suffix is rejected");
    check_bad("1MB", "multi-character suffix is rejected");
    check_bad("1.5M", "decimal point is rejected");
    check_bad("-5", "negative value is rejected");
    check_bad("+5", "leading plus is rejected");
    check_bad(" 1M", "leading whitespace is rejected");
    check_bad("1M ", "trailing whitespace is rejected");
    check_bad("1 M", "internal whitespace is rejected");
    check_bad("abc", "non-numeric input is rejected");
}

static void test_out_unchanged_on_failure()
{
    std::size_t value = 999;
    bool ok = parse_size("garbage", value);
    check(!ok && value == 999, "out is left alone when parsing fails");
}

int main()
{
    test_spec_examples();
    test_no_suffix();
    test_lowercase_suffix();
    test_multipliers_are_binary();
    test_boundaries();
    test_malformed();
    test_out_unchanged_on_failure();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}