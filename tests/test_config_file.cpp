/**
 * Name: Philip Marino
 * Date: September 6, 2026
 * Synopsis: Unit tests for the configuration file parser. Verifies comment
 *           stripping, whitespace handling, duplicate keys, and the fatal
 *           conditions named in the project specification. Test files are
 *           written to a temporary path and removed afterward.
 */

#include "../src/util.cpp"
#include "../src/config.cpp"
#include "../src/config_file.cpp"

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <string>

static uint32_t failures = 0;

static const char *TEST_PATH = "build/test_config_file.tmp";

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

// Writes contents to the temporary test file, replacing whatever was there.
static void write_test_file(const std::string &contents)
{
    std::ofstream file(TEST_PATH);
    file << contents;
    file.close();
}

// Parses contents as a configuration file on top of the defaults.
static bool parse_text(const std::string &contents,
                       std::map<std::string, std::string> &config,
                       std::string &error)
{
    write_test_file(contents);
    config = default_config_map();
    error = "";
    return parse_config_file(TEST_PATH, config, error);
}

static void test_simple_key_value()
{
    std::map<std::string, std::string> config;
    std::string error;

    bool ok = parse_text("harts 2\n", config, error);

    check(ok, "a single key/value line parses");
    check(config["harts"] == "2", "the value overwrites the default");
}

static void test_unspecified_keys_keep_defaults()
{
    std::map<std::string, std::string> config;
    std::string error;

    parse_text("harts 2\n", config, error);

    check(config["mem"] == "1M", "an unmentioned key keeps its default");
    check(config["hz"] == "100", "another unmentioned key keeps its default");
}

static void test_whitespace_between_key_and_value()
{
    std::map<std::string, std::string> config;
    std::string error;

    parse_text("harts     2\n", config, error);
    check(config["harts"] == "2", "extra spaces between key and value are fine");

    parse_text("harts\t\t2\n", config, error);
    check(config["harts"] == "2", "tabs between key and value are fine");

    parse_text("   harts 2   \n", config, error);
    check(config["harts"] == "2", "leading and trailing whitespace is trimmed");
}

static void test_comments()
{
    std::map<std::string, std::string> config;
    std::string error;

    parse_text("harts 2 # two harts\n", config, error);
    check(config["harts"] == "2", "an inline comment is stripped from the value");

    parse_text("# harts 8\nharts 2\n", config, error);
    check(config["harts"] == "2", "a commented line is not parsed");

    bool ok = parse_text("#harts 8\n", config, error);
    check(ok && config["harts"] == "4", "a commented key keeps its default");

    ok = parse_text("##############\n# a comment  #\n##############\n", config, error);
    check(ok, "a file of only comments parses");
}

static void test_blank_lines()
{
    std::map<std::string, std::string> config;
    std::string error;

    bool ok = parse_text("\n\nharts 2\n\n   \n\t\n", config, error);

    check(ok, "blank and whitespace-only lines are ignored");
    check(config["harts"] == "2", "keys around blank lines still parse");
}

static void test_empty_file()
{
    std::map<std::string, std::string> config;
    std::string error;

    bool ok = parse_text("", config, error);

    check(ok, "an empty file parses");
    check(config["harts"] == "4", "an empty file leaves every default alone");
}

static void test_duplicate_keys()
{
    std::map<std::string, std::string> config;
    std::string error;

    parse_text("cC dir\ncC snoop\n", config, error);
    check(config["cC"] == "snoop", "the last duplicate wins");

    parse_text("harts 2\nharts 8\nharts 16\n", config, error);
    check(config["harts"] == "16", "the last of three duplicates wins");
}

static void test_values_containing_commas()
{
    std::map<std::string, std::string> config;
    std::string error;

    parse_text("c2 sa,4\n", config, error);
    check(config["c2"] == "sa,4", "a value with a comma survives intact");

    parse_text("c2 sa,4 # sixteen ways\n", config, error);
    check(config["c2"] == "sa,4", "a comma value with an inline comment is clean");
}

static void test_order_does_not_matter()
{
    std::map<std::string, std::string> first;
    std::map<std::string, std::string> second;
    std::string error;

    parse_text("harts 2\nmem 512K\n", first, error);
    parse_text("mem 512K\nharts 2\n", second, error);

    check(first["harts"] == second["harts"] && first["mem"] == second["mem"],
          "key order in the file does not change the result");
}

static void test_excluded_keys_are_fatal()
{
    std::map<std::string, std::string> config;
    std::string error;

    bool ok = parse_text("f other.cfg\n", config, error);
    check(!ok && !error.empty(), "the f key is rejected");

    ok = parse_text("i program.elf\n", config, error);
    check(!ok && !error.empty(), "the i key is rejected");

    ok = parse_text("o out.txt\n", config, error);
    check(!ok && !error.empty(), "the o key is rejected");
}

static void test_unknown_key_is_fatal()
{
    std::map<std::string, std::string> config;
    std::string error;

    bool ok = parse_text("nonsense 5\n", config, error);
    check(!ok && !error.empty(), "an unknown key is rejected");

    ok = parse_text("HARTS 2\n", config, error);
    check(!ok, "a differently-cased key is a different, unknown key");
}

static void test_missing_value_is_fatal()
{
    std::map<std::string, std::string> config;
    std::string error;

    bool ok = parse_text("harts\n", config, error);
    check(!ok && !error.empty(), "a key with no value is rejected");

    ok = parse_text("harts # two\n", config, error);
    check(!ok, "a key whose only value is a comment is rejected");
}

static void test_missing_file_is_fatal()
{
    std::map<std::string, std::string> config = default_config_map();
    std::string error;

    bool ok = parse_config_file("build/does_not_exist.cfg", config, error);
    check(!ok && !error.empty(), "a file that cannot be opened is rejected");
}

static void test_error_names_the_line()
{
    std::map<std::string, std::string> config;
    std::string error;

    parse_text("harts 2\nmem 512K\nnonsense 5\n", config, error);

    check(error.find("3") != std::string::npos,
          "the error message names the offending line number");
}

static void test_example_file_from_the_spec()
{
    std::map<std::string, std::string> config;
    std::string error;

    std::string contents =
        "harts 2      # 2 harts\n"
        "m     on     # RV32M on\n"
        "a     off    # RV32A off\n"
        "bp    32     # Branch predictor table has 32 slots\n"
        "bpD   3      # Default prediction is \"Strongly Taken\"\n"
        "tlb   32     # TLB has 32 slots\n"
        "mmu   on     # Turn MMU on\n"
        "mem   512K   # 524,288 bytes\n"
        "hz    10M    # 10,000,000 Hz\n"
        "c1    dm     # L1 cache is direct-mapped\n"
        "cS1   4K     # L1 cache is 4KB\n"
        "c2    sa,4   # L2 cache is set-associative with 2^4=16 ways\n"
        "cS2   8K     # L2 cache is 8KB\n"
        "c3    fa     # L3 cache is fully-associative\n"
        "cS3   16K    # L3 cache is 16KB\n"
        "cB1   4      # Block size of L1 = 2^4 = 16B\n"
        "cB2   5      # Block size of L2 = 2^5 = 32B\n"
        "cC    dir    # Directory cache coherency\n"
        "############################################\n"
        "## Anything after the pound sign is ignored #\n"
        "############################################\n"
        "# Blank lines and lines with only whitespace are ignored, too.\n"
        "\n"
        "   \n"
        "# The following line is commented and will not be parsed\n"
        "#cB2 6\n"
        "cC    snoop  # Duplicate key, snoop is the value taken.\n";

    bool ok = parse_text(contents, config, error);

    check(ok, "the specification's example file parses");
    check(config["harts"] == "2", "the example sets harts to 2");
    check(config["a"] == "off", "the example turns RV32A off");
    check(config["mem"] == "512K", "the example sets memory to 512K");
    check(config["hz"] == "10M", "the example sets the frequency to 10M");
    check(config["c2"] == "sa,4", "the example sets L2 to 16-way set-associative");
    check(config["cB2"] == "5", "the commented cB2 line did not override the real one");
    check(config["cC"] == "snoop", "the duplicate coherency key takes its last value");
    check(config["cS3"] == "16K", "the example sets L3 to 16K");
    check(config["cE1"] == "fifo", "a key the example omits keeps its default");
}

int main()
{
    test_simple_key_value();
    test_unspecified_keys_keep_defaults();
    test_whitespace_between_key_and_value();
    test_comments();
    test_blank_lines();
    test_empty_file();
    test_duplicate_keys();
    test_values_containing_commas();
    test_order_does_not_matter();
    test_excluded_keys_are_fatal();
    test_unknown_key_is_fatal();
    test_missing_value_is_fatal();
    test_missing_file_is_fatal();
    test_error_names_the_line();
    test_example_file_from_the_spec();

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