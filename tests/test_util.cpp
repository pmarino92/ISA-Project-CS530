/**
 * Name: Philip Marino
 * Date: August 26, 2026
 * Synopsis: Unit tests for the shared utility functions. Verifies the
 *           size-suffix parser against the values named in the project
 *           specification, along with malformed input and overflow cases,
 *           and verifies the sign extension function across the immediate
 *           widths used by the RISC-V instruction formats.
 */

#include "../src/util.cpp"

#include <cstdint>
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

static void check_ok(const char *text, uint64_t expected, const char *label)
{
    uint64_t value = 0;
    bool ok = parse_size(text, value);
    check(ok && value == expected, label);
}

static void check_bad(const char *text, const char *label)
{
    uint64_t value = 12345;
    bool ok = parse_size(text, value);
    check(!ok && value == 12345, label);
}

static void check_extend(uint32_t value, uint32_t sign_bit, uint32_t expected, const char *label)
{
    check(sign_extend(value, sign_bit) == expected, label);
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
    check_ok("4G", 4294967296ULL, "4G is exactly the 32-bit address space");
    check_bad("5G", "5G exceeds the address space");
    check_bad("4294967297", "one byte past the address space is rejected");
    check_ok("4294967296", 4294967296ULL, "the address space size itself parses");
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
    uint64_t value = 999;
    bool ok = parse_size("garbage", value);
    check(!ok && value == 999, "out is left alone when parsing fails");
}

/* I-type immediates are 12 bits wide, so the sign bit index is 11. */
static void test_itype_immediates()
{
    check_extend(0x000, 11, 0x00000000, "I-type zero stays zero");
    check_extend(0x001, 11, 0x00000001, "I-type positive one is unchanged");
    check_extend(0x7FF, 11, 0x000007FF, "I-type largest positive is unchanged");
    check_extend(0x800, 11, 0xFFFFF800, "I-type most negative extends");
    check_extend(0xFFF, 11, 0xFFFFFFFF, "I-type negative one extends to all ones");
    check_extend(0xFFE, 11, 0xFFFFFFFE, "I-type negative two extends");
}

/* B-type immediates are 13 bits wide, so the sign bit index is 12. */
static void test_btype_immediates()
{
    check_extend(0x0FFF, 12, 0x00000FFF, "B-type largest positive is unchanged");
    check_extend(0x1000, 12, 0xFFFFF000, "B-type most negative extends");
    check_extend(0x1FFF, 12, 0xFFFFFFFF, "B-type negative one extends to all ones");
}

/* U-type immediates are 20 bits wide, so the sign bit index is 19. */
static void test_utype_immediates()
{
    check_extend(0x7FFFF, 19, 0x0007FFFF, "U-type largest positive is unchanged");
    check_extend(0x80000, 19, 0xFFF80000, "U-type most negative extends");
    check_extend(0xFFFFF, 19, 0xFFFFFFFF, "U-type negative one extends to all ones");
}

/* J-type immediates are 21 bits wide, so the sign bit index is 20. */
static void test_jtype_immediates()
{
    check_extend(0x0FFFFF, 20, 0x000FFFFF, "J-type largest positive is unchanged");
    check_extend(0x100000, 20, 0xFFF00000, "J-type most negative extends");
    check_extend(0x1FFFFF, 20, 0xFFFFFFFF, "J-type negative one extends to all ones");
}

static void test_sign_bit_boundaries()
{
    check_extend(0x00000000, 31, 0x00000000, "sign bit 31 leaves zero alone");
    check_extend(0x7FFFFFFF, 31, 0x7FFFFFFF, "sign bit 31 leaves positive alone");
    check_extend(0x80000000, 31, 0x80000000, "sign bit 31 leaves negative alone");
    check_extend(0xFFFFFFFF, 31, 0xFFFFFFFF, "sign bit 31 is already 32 bits wide");

    check_extend(0, 0, 0x00000000, "sign bit 0 leaves zero alone");
    check_extend(1, 0, 0xFFFFFFFF, "sign bit 0 treats one as negative");
}

static void test_bits_above_sign_are_discarded()
{
    check_extend(0xFFFFF7FF, 11, 0x000007FF, "high garbage above a positive is cleared");
    check_extend(0xFFFFF800, 11, 0xFFFFF800, "high garbage above a negative is rebuilt");
    check_extend(0x12345001, 11, 0x00000001, "unrelated high bits do not affect the result");
}

static void test_byte_and_halfword_widths()
{
    check_extend(0x7F, 7, 0x0000007F, "byte largest positive is unchanged");
    check_extend(0x80, 7, 0xFFFFFF80, "byte most negative extends");
    check_extend(0xFF, 7, 0xFFFFFFFF, "byte negative one extends to all ones");

    check_extend(0x7FFF, 15, 0x00007FFF, "halfword largest positive is unchanged");
    check_extend(0x8000, 15, 0xFFFF8000, "halfword most negative extends");
    check_extend(0xFFFF, 15, 0xFFFFFFFF, "halfword negative one extends to all ones");
}

static void check_hz_ok(const char *text, uint64_t expected, const char *label)
{
    uint64_t value = 0;
    bool ok = parse_frequency(text, value);
    check(ok && value == expected, label);
}

static void check_hz_bad(const char *text, const char *label)
{
    uint64_t value = 12345;
    bool ok = parse_frequency(text, value);
    check(!ok && value == 12345, label);
}

static void test_frequency_defaults()
{
    check_hz_ok("100", 100, "the default 100 parses as 100 hertz");
    check_hz_ok("0", 0, "zero hertz parses");
    check_hz_ok("1", 1, "one hertz parses");
}

static void test_frequency_multipliers_are_decimal()
{
    check_hz_ok("1K", 1000, "1K is 1000 hertz, not 1024");
    check_hz_ok("1M", 1000000, "1M is one million hertz");
    check_hz_ok("1G", 1000000000, "1G is one billion hertz");
    check_hz_ok("100M", 100000000, "100M is one hundred million hertz");
}

static void test_frequency_lowercase_suffix()
{
    check_hz_ok("1k", 1000, "lowercase k accepted");
    check_hz_ok("2m", 2000000, "lowercase m accepted");
    check_hz_ok("3g", 3000000000, "lowercase g accepted");
}

static void test_frequency_boundaries()
{
    check_hz_ok("4294967295", 4294967295ULL, "the largest 32-bit frequency parses");
    check_hz_bad("4294967296", "one past the 32-bit limit is rejected");
    check_hz_bad("5G", "5G exceeds the frequency limit");
    check_hz_ok("4G", 4000000000ULL, "4G fits in 32 bits");
}

static void test_frequency_malformed()
{
    check_hz_bad("", "empty string is rejected");
    check_hz_bad("M", "suffix with no digits is rejected");
    check_hz_bad("1X", "unknown suffix is rejected");
    check_hz_bad("1MHz", "multi-character suffix is rejected");
    check_hz_bad("1.5M", "decimal point is rejected");
    check_hz_bad("-100", "negative value is rejected");
    check_hz_bad(" 100", "leading whitespace is rejected");
    check_hz_bad("100 ", "trailing whitespace is rejected");
    check_hz_bad("abc", "non-numeric input is rejected");
}

static void test_frequency_differs_from_size()
{
    uint64_t hz = 0;
    uint64_t bytes = 0;

    parse_frequency("1K", hz);
    parse_size("1K", bytes);

    check(hz == 1000 && bytes == 1024,
          "the same suffix means 1000 for frequency and 1024 for size");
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

    test_itype_immediates();
    test_btype_immediates();
    test_utype_immediates();
    test_jtype_immediates();
    test_sign_bit_boundaries();
    test_bits_above_sign_are_discarded();
    test_byte_and_halfword_widths();

    test_frequency_defaults();
    test_frequency_multipliers_are_decimal();
    test_frequency_lowercase_suffix();
    test_frequency_boundaries();
    test_frequency_malformed();
    test_frequency_differs_from_size();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}