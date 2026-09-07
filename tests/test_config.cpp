/**
 * Name: Philip Marino
 * Date: September 4, 2026
 * Synopsis: Unit tests for the configuration defaults. Verifies that the
 *           default configuration map contains exactly the keys named in
 *           the project specification with their documented default values,
 *           and that a freshly constructed MachineConfig agrees with them.
 */

#include "../src/util.cpp"
#include "../src/config.cpp"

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

    check(config.size() == 30, "the default map holds exactly thirty keys");

    check(config.count("f") == 1, "the map has a key for -f");
    check(config.count("i") == 1, "the map has a key for -i");
    check(config.count("o") == 1, "the map has a key for -o");
    check(config.count("m") == 1, "the map has a key for -m");
    check(config.count("a") == 1, "the map has a key for -a");
    check(config.count("mem") == 1, "the map has a key for -mem");
    check(config.count("harts") == 1, "the map has a key for -harts");
    check(config.count("hz") == 1, "the map has a key for -hz");
    check(config.count("cL") == 1, "the map has a key for -cL");
    check(config.count("cC") == 1, "the map has a key for -cC");
    check(config.count("bp") == 1, "the map has a key for -bp");
    check(config.count("bpD") == 1, "the map has a key for -bpD");
    check(config.count("mmu") == 1, "the map has a key for -mmu");
    check(config.count("tlb") == 1, "the map has a key for -tlb");
    check(config.count("tlbE") == 1, "the map has a key for -tlbE");
}

static void test_keys_are_case_sensitive()
{
    std::map<std::string, std::string> config = default_config_map();

    // Switches are case-sensitive, so a differently-cased spelling is a
    // different switch entirely and must not be present in the map.
    check(config.count("cl") == 0, "cL is not matched by a lowercase key");
    check(config.count("cc") == 0, "cC is not matched by a lowercase key");
    check(config.count("cs1") == 0, "cS1 is not matched by a lowercase key");
    check(config.count("bpd") == 0, "bpD is not matched by a lowercase key");
    check(config.count("tlbe") == 0, "tlbE is not matched by a lowercase key");
    check(config.count("MEM") == 0, "mem is not matched by an uppercase key");
}

static void test_map_keys_have_no_dash()
{
    std::map<std::string, std::string> config = default_config_map();

    check(config.count("-mem") == 0, "keys are stored without a leading dash");
    check(config.count("-f") == 0, "the file key is stored without a dash");
    check(config.count("-cS1") == 0, "cache keys are stored without a dash");
    check(config.count("-tlbE") == 0, "TLB keys are stored without a dash");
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
    check_key(config, "harts", "4", "-harts defaults to 4");
    check_key(config, "hz", "100", "-hz defaults to 100");
}

static void test_cache_map_defaults()
{
    std::map<std::string, std::string> config = default_config_map();

    check_key(config, "cL", "3", "-cL defaults to three levels");
    check_key(config, "cC", "snoop", "-cC defaults to snooping coherency");

    check_key(config, "c1", "dm", "L1 defaults to direct-mapped");
    check_key(config, "cS1", "1K", "L1 defaults to 1K");
    check_key(config, "cB1", "4", "L1 defaults to 16 byte blocks");
    check_key(config, "cW1", "wt", "L1 defaults to write-through");
    check_key(config, "cE1", "fifo", "L1 defaults to FIFO eviction");

    check_key(config, "c2", "sa,3", "L2 defaults to 8-way set-associative");
    check_key(config, "cS2", "2K", "L2 defaults to 2K");
    check_key(config, "cB2", "5", "L2 defaults to 32 byte blocks");
    check_key(config, "cW2", "wt", "L2 defaults to write-through");
    check_key(config, "cE2", "lru", "L2 defaults to LRU eviction");

    check_key(config, "c3", "fa", "L3 defaults to fully associative");
    check_key(config, "cS3", "4K", "L3 defaults to 4K");
    check_key(config, "cB3", "6", "L3 defaults to 64 byte blocks");
    check_key(config, "cW3", "wb", "L3 defaults to write-back");
    check_key(config, "cE3", "lfu", "L3 defaults to LFU eviction");
}

static void test_predictor_and_mmu_map_defaults()
{
    std::map<std::string, std::string> config = default_config_map();

    check_key(config, "bp", "64", "-bp defaults to 64 rows");
    check_key(config, "bpD", "0", "-bpD defaults to strongly not taken");
    check_key(config, "mmu", "on", "-mmu defaults to on");
    check_key(config, "tlb", "8", "-tlb defaults to 8 slots");
    check_key(config, "tlbE", "lru", "-tlbE defaults to LRU eviction");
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
    check(config.hart_count == 4, "hart count starts at 4");
    check(config.frequency == 100, "frequency starts at 100 hertz");
}

static void test_cache_struct_defaults()
{
    MachineConfig config;

    check(config.cache_levels == 3, "cache levels start at three");
    check(config.coherency == COHERENCY_SNOOP, "coherency starts at snooping");

    check(config.l1_cache.type == CACHE_DIRECT_MAPPED, "L1 starts direct-mapped");
    check(config.l1_cache.size == 1024, "L1 starts at 1K");
    check(config.l1_cache.block_exponent == 4, "L1 blocks start at 16 bytes");
    check(config.l1_cache.write_policy == WRITE_THROUGH, "L1 starts write-through");
    check(config.l1_cache.eviction_policy == EVICT_FIFO, "L1 starts FIFO");

    check(config.l2_cache.type == CACHE_SET_ASSOCIATIVE, "L2 starts set-associative");
    check(config.l2_cache.ways_exponent == 3, "L2 starts at 8 ways");
    check(config.l2_cache.size == 2048, "L2 starts at 2K");
    check(config.l2_cache.block_exponent == 5, "L2 blocks start at 32 bytes");
    check(config.l2_cache.write_policy == WRITE_THROUGH, "L2 starts write-through");
    check(config.l2_cache.eviction_policy == EVICT_LRU, "L2 starts LRU");

    check(config.l3_cache.type == CACHE_FULLY_ASSOCIATIVE, "L3 starts fully associative");
    check(config.l3_cache.size == 4096, "L3 starts at 4K");
    check(config.l3_cache.block_exponent == 6, "L3 blocks start at 64 bytes");
    check(config.l3_cache.write_policy == WRITE_BACK, "L3 starts write-back");
    check(config.l3_cache.eviction_policy == EVICT_LFU, "L3 starts LFU");
}

static void test_predictor_and_mmu_struct_defaults()
{
    MachineConfig config;

    check(config.bp_rows == 64, "the branch target buffer starts at 64 rows");
    check(config.bp_default == 0, "the default prediction starts strongly not taken");
    check(config.mmu_enabled, "the MMU starts enabled");
    check(config.tlb_slots == 8, "the TLB starts at 8 slots");
    check(config.tlb_eviction == EVICT_LRU, "the TLB starts LRU");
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

    check((config_map["mmu"] == "on") == config.mmu_enabled,
          "the map and the struct agree on the MMU default");

    uint64_t mem_from_map = 0;
    bool mem_parsed = parse_size(config_map["mem"], mem_from_map);
    check(mem_parsed && mem_from_map == config.memory_size,
          "the map's memory default parses to the struct's value");

    uint64_t hz_from_map = 0;
    bool hz_parsed = parse_frequency(config_map["hz"], hz_from_map);
    check(hz_parsed && hz_from_map == config.frequency,
          "the map's frequency default parses to the struct's value");
}

static void test_cache_sizes_agree_with_map()
{
    std::map<std::string, std::string> config_map = default_config_map();
    MachineConfig config;

    uint64_t l1_size = 0;
    bool l1_parsed = parse_size(config_map["cS1"], l1_size);
    check(l1_parsed && l1_size == config.l1_cache.size,
          "the map's L1 size default parses to the struct's value");

    uint64_t l2_size = 0;
    bool l2_parsed = parse_size(config_map["cS2"], l2_size);
    check(l2_parsed && l2_size == config.l2_cache.size,
          "the map's L2 size default parses to the struct's value");

    uint64_t l3_size = 0;
    bool l3_parsed = parse_size(config_map["cS3"], l3_size);
    check(l3_parsed && l3_size == config.l3_cache.size,
          "the map's L3 size default parses to the struct's value");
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
    test_keys_are_case_sensitive();
    test_map_keys_have_no_dash();
    test_map_default_values();
    test_cache_map_defaults();
    test_predictor_and_mmu_map_defaults();
    test_struct_defaults();
    test_cache_struct_defaults();
    test_predictor_and_mmu_struct_defaults();
    test_struct_agrees_with_map();
    test_cache_sizes_agree_with_map();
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