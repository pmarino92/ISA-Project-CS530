/**
 * Name: Philip Marino
 * Date: September 4, 2026
 * Synopsis: Unit tests for the configuration defaults. Verifies that the
 *           default configuration map contains exactly the keys named in
 *           the project specification with their documented default values,
 *           and that a freshly constructed MachineConfig agrees with them.
 */

#include "../src/config.cpp"
#include "../src/util.cpp"

#include <cstdint>
#include <iostream>
#include <map>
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

static void check_key(const std::map<std::string, std::string> &config,
                      const std::string &key,
                      const std::string &expected,
                      const char *label)
{
    std::map<std::string, std::string>::const_iterator it = config.find(key);
    check(it != config.end() && it->second == expected, label);
}

static void test_map_has_expected_keys()
{
    std::map<std::string, std::string> config = default_config_map();

    check(config.size() == 6, "the default map holds exactly six keys");

    check(config.count("f") == 1, "the map has a key for -f");
    check(config.count("i") == 1, "the map has a key for -i");
    check(config.count("o") == 1, "the map has a key for -o");
    check(config.count("m") == 1, "the map has a key for -m");
    check(config.count("a") == 1, "the map has a key for -a");
    check(config.count("mem") == 1, "the map has a key for -mem");
}

static void test_map_keys_have_no_dash()
{
    std::map<std::string, std::string> config = default_config_map();

    check(config.count("-mem") == 0, "keys are stored without a leading dash");
    check(config.count("-f") == 0, "the file key is stored without a dash");
}

static void test_map_default_values()
{
    std::map<std::string, std::string> config = default_config_map();

    check_key(config, "f", "", "-f defaults to no configuration file");
    check_key(config, "i", "", "-i has no default value");
    check_key(config, "o", "-", "-o defaults to standard output");
    check_key(config, "m", "on", "-m defaults to on");
    check_key(config, "a", "on", "-a defaults to on");
    check_key(config, "mem", "1M", "-mem defaults to 1M");
}

static void test_struct_defaults()
{
    MachineConfig config;

    check(config.config_file == "", "config_file starts empty");
    check(config.input_file == "", "input_file starts empty");
    check(config.output_file == "-", "output_file starts as standard output");
    check(config.rv32m_enabled, "the RV32M extension starts enabled");
    check(config.rv32a_enabled, "the RV32A extension starts enabled");
    check(config.memory_size == 1048576, "memory size starts at 1M");
}

static void test_struct_agrees_with_map()
{
    std::map<std::string, std::string> config_map = default_config_map();
    MachineConfig config;

    check(config_map["o"] == config.output_file,
          "the map and the struct agree on the output default");

    check((config_map["m"] == "on") == config.rv32m_enabled,
          "the map and the struct agree on the RV32M default");

    check((config_map["a"] == "on") == config.rv32a_enabled,
          "the map and the struct agree on the RV32A default");

    uint64_t mem_from_map = 0;
    bool parsed = parse_size(config_map["mem"], mem_from_map);
    check(parsed && mem_from_map == config.memory_size,
          "the map's memory default parses to the struct's value");
}

static void test_map_is_a_fresh_copy()
{
    std::map<std::string, std::string> first = default_config_map();
    first["mem"] = "512M";

    std::map<std::string, std::string> second = default_config_map();
    check_key(second, "mem", "1M", "modifying one map does not affect the next");
}

int main()
{
    test_map_has_expected_keys();
    test_map_keys_have_no_dash();
    test_map_default_values();
    test_struct_defaults();
    test_struct_agrees_with_map();
    test_map_is_a_fresh_copy();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}