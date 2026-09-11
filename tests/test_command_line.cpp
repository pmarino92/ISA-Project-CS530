/**
 * Name: Philip Marino
 * Date: September 6, 2026
 * Synopsis: Unit tests for the command line parser. Verifies that switches
 *           are matched as whole tokens, that a switch given twice takes
 *           its last value, and that the fatal conditions named in the
 *           project specification are caught.
 */

#include "../src/util.cpp"
#include "../src/config.cpp"
#include "../src/command_line.cpp"

#include <cstdint>
#include <iostream>
#include <map>
#include <string>
#include <vector>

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

// Runs the parser over a list of arguments, standing in for argv. The
// program name is prepended, since the parser skips it.
static bool parse_args(const std::vector<std::string> &args,
                       std::map<std::string, std::string> &config,
                       std::string &error)
{
    std::vector<char *> argv;
    std::vector<std::string> storage;

    storage.push_back("vm");
    for (uint32_t i = 0; i < args.size(); i += 1)
    {
        storage.push_back(args[i]);
    }

    for (uint32_t i = 0; i < storage.size(); i += 1)
    {
        argv.push_back(&storage[i][0]);
    }

    config = default_config_map();
    error = "";

    return parse_command_line(static_cast<int32_t>(argv.size()), &argv[0], config, error);
}

// Runs the file-switch pass over a list of arguments.
static bool find_file(const std::vector<std::string> &args,
                      std::string &path,
                      std::string &error)
{
    std::vector<char *> argv;
    std::vector<std::string> storage;

    storage.push_back("vm");
    for (uint32_t i = 0; i < args.size(); i += 1)
    {
        storage.push_back(args[i]);
    }

    for (uint32_t i = 0; i < storage.size(); i += 1)
    {
        argv.push_back(&storage[i][0]);
    }

    path = "";
    error = "";

    return find_config_file_switch(static_cast<int32_t>(argv.size()), &argv[0], path, error);
}

static void test_no_arguments()
{
    std::map<std::string, std::string> config;
    std::string error;

    std::vector<std::string> args;
    bool ok = parse_args(args, config, error);

    check(ok, "an empty command line parses");
    check(config["harts"] == "4", "every key keeps its default");
}

static void test_single_switch()
{
    std::map<std::string, std::string> config;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-harts");
    args.push_back("2");

    bool ok = parse_args(args, config, error);

    check(ok, "a single switch parses");
    check(config["harts"] == "2", "the switch overwrites the default");
    check(config["mem"] == "1M", "an unmentioned key keeps its default");
}

static void test_several_switches()
{
    std::map<std::string, std::string> config;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-harts");
    args.push_back("8");
    args.push_back("-mem");
    args.push_back("512K");
    args.push_back("-hz");
    args.push_back("10M");

    bool ok = parse_args(args, config, error);

    check(ok, "several switches parse");
    check(config["harts"] == "8", "the first switch applied");
    check(config["mem"] == "512K", "the second switch applied");
    check(config["hz"] == "10M", "the third switch applied");
}

static void test_order_does_not_matter()
{
    std::map<std::string, std::string> first;
    std::map<std::string, std::string> second;
    std::string error;

    std::vector<std::string> forward;
    forward.push_back("-harts");
    forward.push_back("2");
    forward.push_back("-mem");
    forward.push_back("512K");

    std::vector<std::string> backward;
    backward.push_back("-mem");
    backward.push_back("512K");
    backward.push_back("-harts");
    backward.push_back("2");

    parse_args(forward, first, error);
    parse_args(backward, second, error);

    check(first["harts"] == second["harts"] && first["mem"] == second["mem"],
          "switch order does not change the result");
}

static void test_prefix_switches_are_distinct()
{
    std::map<std::string, std::string> config;
    std::string error;

    // -m is a prefix of both -mem and -mmu, and a parser that matched on
    // prefixes would confuse them.
    std::vector<std::string> args;
    args.push_back("-m");
    args.push_back("off");
    args.push_back("-mem");
    args.push_back("2M");
    args.push_back("-mmu");
    args.push_back("off");

    bool ok = parse_args(args, config, error);

    check(ok, "switches sharing a prefix all parse");
    check(config["m"] == "off", "-m took its own value");
    check(config["mem"] == "2M", "-mem was not read as -m");
    check(config["mmu"] == "off", "-mmu was not read as -m");
}

static void test_more_prefix_switches()
{
    std::map<std::string, std::string> config;
    std::string error;

    // -bp is a prefix of -bpD, and -tlb is a prefix of -tlbE.
    std::vector<std::string> args;
    args.push_back("-bp");
    args.push_back("32");
    args.push_back("-bpD");
    args.push_back("3");
    args.push_back("-tlb");
    args.push_back("16");
    args.push_back("-tlbE");
    args.push_back("fifo");

    bool ok = parse_args(args, config, error);

    check(ok, "the remaining prefix pairs all parse");
    check(config["bp"] == "32", "-bp took its own value");
    check(config["bpD"] == "3", "-bpD was not read as -bp");
    check(config["tlb"] == "16", "-tlb took its own value");
    check(config["tlbE"] == "fifo", "-tlbE was not read as -tlb");
}

static void test_case_sensitivity()
{
    std::map<std::string, std::string> config;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-cL");
    args.push_back("1");

    bool ok = parse_args(args, config, error);
    check(ok && config["cL"] == "1", "-cL parses");

    std::vector<std::string> wrong_case;
    wrong_case.push_back("-cl");
    wrong_case.push_back("1");

    ok = parse_args(wrong_case, config, error);
    check(!ok, "-cl is a different, unknown switch");
}

static void test_repeated_switch_takes_the_last()
{
    std::map<std::string, std::string> config;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-harts");
    args.push_back("2");
    args.push_back("-harts");
    args.push_back("8");
    args.push_back("-harts");
    args.push_back("16");

    bool ok = parse_args(args, config, error);

    check(ok, "a repeated switch parses");
    check(config["harts"] == "16", "the last value of a repeated switch wins");
}

static void test_values_containing_commas()
{
    std::map<std::string, std::string> config;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-c2");
    args.push_back("sa,4");

    bool ok = parse_args(args, config, error);

    check(ok && config["c2"] == "sa,4", "a value with a comma survives intact");
}

static void test_values_may_look_like_switches()
{
    std::map<std::string, std::string> config;
    std::string error;

    // The output destination is a lone dash, which must be taken as a
    // value rather than mistaken for a switch.
    std::vector<std::string> args;
    args.push_back("-o");
    args.push_back("-");

    bool ok = parse_args(args, config, error);

    check(ok && config["o"] == "-", "a dash is accepted as the output value");
}

static void test_unknown_switch_is_fatal()
{
    std::map<std::string, std::string> config;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-nonsense");
    args.push_back("5");

    bool ok = parse_args(args, config, error);

    check(!ok && !error.empty(), "an unknown switch is rejected");
}

static void test_missing_value_is_fatal()
{
    std::map<std::string, std::string> config;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-harts");

    bool ok = parse_args(args, config, error);

    check(!ok && !error.empty(), "a switch with no value is rejected");
}

static void test_bare_argument_is_fatal()
{
    std::map<std::string, std::string> config;
    std::string error;

    std::vector<std::string> args;
    args.push_back("program.elf");

    bool ok = parse_args(args, config, error);
    check(!ok && !error.empty(), "a bare argument is rejected");

    std::vector<std::string> trailing;
    trailing.push_back("-harts");
    trailing.push_back("2");
    trailing.push_back("leftover");

    ok = parse_args(trailing, config, error);
    check(!ok, "a bare argument after a valid switch is rejected");
}

static void test_finds_config_file_switch()
{
    std::string path;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-f");
    args.push_back("machine.cfg");

    bool ok = find_file(args, path, error);

    check(ok && path == "machine.cfg", "the file switch is found");
}

static void test_config_file_switch_among_others()
{
    std::string path;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-harts");
    args.push_back("2");
    args.push_back("-f");
    args.push_back("machine.cfg");
    args.push_back("-mem");
    args.push_back("512K");

    bool ok = find_file(args, path, error);

    check(ok && path == "machine.cfg", "the file switch is found among others");
}

static void test_no_config_file_switch()
{
    std::string path;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-harts");
    args.push_back("2");

    bool ok = find_file(args, path, error);

    check(ok && path.empty(), "an absent file switch is not an error");
}

static void test_repeated_config_file_switch()
{
    std::string path;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-f");
    args.push_back("first.cfg");
    args.push_back("-f");
    args.push_back("second.cfg");

    bool ok = find_file(args, path, error);

    check(ok && path == "second.cfg", "the last file switch wins");
}

static void test_config_file_switch_missing_value()
{
    std::string path;
    std::string error;

    std::vector<std::string> args;
    args.push_back("-f");

    bool ok = find_file(args, path, error);

    std::cout << "  [ok=" << ok << " path=\"" << path << "\" error=\"" << error << "\"]\n";

    check(!ok && !error.empty(), "a file switch with no value is rejected");
}

static void test_file_pass_ignores_other_switches()
{
    std::string path;
    std::string error;

    // The first pass must not reject an unknown switch, since it is only
    // looking for -f. Validation happens on the second pass.
    std::vector<std::string> args;
    args.push_back("-harts");
    args.push_back("2");
    args.push_back("-f");
    args.push_back("machine.cfg");

    bool ok = find_file(args, path, error);

    check(ok && path == "machine.cfg", "the first pass looks only for the file switch");
}

int main()
{
    test_no_arguments();
    test_single_switch();
    test_several_switches();
    test_order_does_not_matter();
    test_prefix_switches_are_distinct();
    test_more_prefix_switches();
    test_case_sensitivity();
    test_repeated_switch_takes_the_last();
    test_values_containing_commas();
    test_values_may_look_like_switches();
    test_unknown_switch_is_fatal();
    test_missing_value_is_fatal();
    test_bare_argument_is_fatal();

    test_finds_config_file_switch();
    test_config_file_switch_among_others();
    test_no_config_file_switch();
    test_repeated_config_file_switch();
    test_config_file_switch_missing_value();
    test_file_pass_ignores_other_switches();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}