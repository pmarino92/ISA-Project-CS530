/**
 * Name: Philip Marino
 * Date: September 7, 2026
 * Synopsis: Unit tests for configuration precedence and conversion.
 *           Verifies that the command line overrides the configuration
 *           file, that the file overrides the defaults, and that invalid
 *           values are caught during conversion.
 */

#include "../src/util.cpp"
#include "../src/config.cpp"
#include "../src/config_file.cpp"
#include "../src/command_line.cpp"
#include "../src/config_convert.cpp"
#include "../src/resolve_config.cpp"

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <vector>

static uint32_t failures = 0;

static const char *TEST_PATH = "build/test_resolve.tmp";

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

static void write_test_file(const std::string &contents)
{
    std::ofstream file(TEST_PATH);
    file << contents;
    file.close();
}

// Resolves a configuration from a list of arguments, standing in for argv.
static bool resolve_args(const std::vector<std::string> &args,
                         MachineConfig &config,
                         std::string &error)
{
    std::vector<std::string> storage;
    std::vector<char *> argv;

    storage.push_back("vm");
    for (uint32_t i = 0; i < args.size(); i += 1)
    {
        storage.push_back(args[i]);
    }

    for (uint32_t i = 0; i < storage.size(); i += 1)
    {
        argv.push_back(&storage[i][0]);
    }

    error = "";

    return resolve_config(static_cast<int32_t>(argv.size()), &argv[0], config, error);
}

static void test_defaults_when_nothing_given()
{
    MachineConfig config;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-i");
    args.push_back("program.elf");

    bool ok = resolve_args(args, config, error);

    check(ok, "a command line with only the input file resolves");
    check(config.memory_size == 1048576, "memory takes its default");
    check(config.hart_count == 4, "harts takes its default");
    check(config.frequency == 100, "frequency takes its default");
}

static void test_command_line_overrides_default()
{
    MachineConfig config;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-i");
    args.push_back("program.elf");
    args.push_back("-mem");
    args.push_back("512K");

    resolve_args(args, config, error);

    check(config.memory_size == 524288, "a switch overrides the default");
}

static void test_file_overrides_default()
{
    MachineConfig config;
    std::string error;

    write_test_file("mem 2M\nharts 8\n");

    std::vector<std::string> args;
    args.push_back("-i");
    args.push_back("program.elf");
    args.push_back("-f");
    args.push_back(TEST_PATH);

    bool ok = resolve_args(args, config, error);

    check(ok, "a configuration file resolves");
    check(config.memory_size == 2097152, "the file overrides the memory default");
    check(config.hart_count == 8, "the file overrides the hart default");
}

static void test_command_line_overrides_file()
{
    MachineConfig config;
    std::string error;

    write_test_file("mem 2M\nharts 8\n");

    std::vector<std::string> args;
    args.push_back("-i");
    args.push_back("program.elf");
    args.push_back("-f");
    args.push_back(TEST_PATH);
    args.push_back("-mem");
    args.push_back("512K");

    resolve_args(args, config, error);

    check(config.memory_size == 524288, "the switch beats the file");
    check(config.hart_count == 8, "a key only the file sets still applies");
}

static void test_switch_before_file_switch_still_wins()
{
    MachineConfig config;
    std::string error;

    write_test_file("mem 2M\n");

    // The overriding switch appears before -f on the command line, which
    // must not change which layer wins.
    std::vector<std::string> args;
    args.push_back("-mem");
    args.push_back("512K");
    args.push_back("-f");
    args.push_back(TEST_PATH);
    args.push_back("-i");
    args.push_back("program.elf");

    resolve_args(args, config, error);

    check(config.memory_size == 524288, "switch position does not affect precedence");
}

static void test_all_three_layers()
{
    MachineConfig config;
    std::string error;

    write_test_file("mem 2M\nharts 8\n");

    std::vector<std::string> args;
    args.push_back("-i");
    args.push_back("program.elf");
    args.push_back("-f");
    args.push_back(TEST_PATH);
    args.push_back("-mem");
    args.push_back("512K");

    resolve_args(args, config, error);

    check(config.memory_size == 524288, "the command line layer wins");
    check(config.hart_count == 8, "the file layer wins where the command line is silent");
    check(config.frequency == 100, "the default layer wins where both are silent");
}

static void test_missing_input_file_is_fatal()
{
    MachineConfig config;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-mem");
    args.push_back("512K");

    bool ok = resolve_args(args, config, error);

    check(!ok && !error.empty(), "a command line with no input file is rejected");
}

static void test_on_off_values()
{
    MachineConfig config;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-i");
    args.push_back("program.elf");
    args.push_back("-m");
    args.push_back("off");
    args.push_back("-a");
    args.push_back("off");
    args.push_back("-mmu");
    args.push_back("off");

    bool ok = resolve_args(args, config, error);

    check(ok, "off values resolve");
    check(!config.rv32m_enabled, "RV32M turned off");
    check(!config.rv32a_enabled, "RV32A turned off");
    check(!config.mmu_enabled, "the MMU turned off");

    std::vector<std::string> bad;
    bad.push_back("-i");
    bad.push_back("program.elf");
    bad.push_back("-m");
    bad.push_back("maybe");

    ok = resolve_args(bad, config, error);
    check(!ok, "a value that is neither on nor off is rejected");
}

static void test_hart_range()
{
    MachineConfig config;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-i");
    args.push_back("program.elf");
    args.push_back("-harts");
    args.push_back("16");

    bool ok = resolve_args(args, config, error);
    check(ok && config.hart_count == 16, "sixteen harts is allowed");

    std::vector<std::string> one;
    one.push_back("-i");
    one.push_back("program.elf");
    one.push_back("-harts");
    one.push_back("1");

    ok = resolve_args(one, config, error);
    check(ok && config.hart_count == 1, "one hart is allowed");

    std::vector<std::string> zero;
    zero.push_back("-i");
    zero.push_back("program.elf");
    zero.push_back("-harts");
    zero.push_back("0");

    ok = resolve_args(zero, config, error);
    check(!ok, "zero harts is rejected");

    std::vector<std::string> too_many;
    too_many.push_back("-i");
    too_many.push_back("program.elf");
    too_many.push_back("-harts");
    too_many.push_back("17");

    ok = resolve_args(too_many, config, error);
    check(!ok, "seventeen harts is rejected");
}

static void test_cache_type_values()
{
    MachineConfig config;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-i");
    args.push_back("program.elf");
    args.push_back("-c1");
    args.push_back("sa,4");

    bool ok = resolve_args(args, config, error);

    check(ok, "a set-associative cache type resolves");
    check(config.l1_cache.type == CACHE_SET_ASSOCIATIVE, "the type is set-associative");
    check(config.l1_cache.ways_exponent == 4, "the ways exponent is read from the value");

    std::vector<std::string> bad;
    bad.push_back("-i");
    bad.push_back("program.elf");
    bad.push_back("-c1");
    bad.push_back("sa");

    ok = resolve_args(bad, config, error);
    check(!ok, "a set-associative type with no exponent is rejected");

    std::vector<std::string> nonsense;
    nonsense.push_back("-i");
    nonsense.push_back("program.elf");
    nonsense.push_back("-c1");
    nonsense.push_back("xx");

    ok = resolve_args(nonsense, config, error);
    check(!ok, "an unknown cache type is rejected");
}

static void test_bad_size_is_fatal()
{
    MachineConfig config;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-i");
    args.push_back("program.elf");
    args.push_back("-mem");
    args.push_back("512X");

    bool ok = resolve_args(args, config, error);

    check(!ok && !error.empty(), "an invalid memory size is rejected");
}

static void test_defaults_all_convert()
{
    MachineConfig config;
    std::string error;

    // Every default value in the map must be one that conversion accepts.
    std::vector<std::string> args;
    args.push_back("-i");
    args.push_back("program.elf");

    bool ok = resolve_args(args, config, error);

    check(ok, "every default value converts cleanly");
    check(config.l2_cache.type == CACHE_SET_ASSOCIATIVE, "the L2 default type converts");
    check(config.l2_cache.ways_exponent == 3, "the L2 default ways exponent converts");
    check(config.l3_cache.write_policy == WRITE_BACK, "the L3 default write policy converts");
    check(config.tlb_eviction == EVICT_LRU, "the TLB default eviction converts");
}

int main()
{
    test_defaults_when_nothing_given();
    test_command_line_overrides_default();
    test_file_overrides_default();
    test_command_line_overrides_file();
    test_switch_before_file_switch_still_wins();
    test_all_three_layers();
    test_missing_input_file_is_fatal();
    test_on_off_values();
    test_hart_range();
    test_cache_type_values();
    test_bad_size_is_fatal();
    test_defaults_all_convert();

    std::remove(TEST_PATH);

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}