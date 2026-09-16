/**
 * Name: Philip Marino
 * Date: September 4, 2026
 * Synopsis: The MachineConfig struct, holding the configuration
 *           the machine is built from. Values arrive as strings from the
 *           command line and configuration file, are resolved by precedence
 *           into a key/value map, and are converted here exactly once.
 */

#pragma once

#include <cstdint>
#include <map>
#include <string>

// how a cache level maps addresses to its lines
enum CacheType
{
    CACHE_DIRECT_MAPPED,
    CACHE_SET_ASSOCIATIVE,
    CACHE_FULLY_ASSOCIATIVE
};

// when a cache level pushes a write through to the next level
enum WritePolicy
{
    WRITE_BACK,
    WRITE_THROUGH
};

// which line a cache level gives up when it needs room
enum EvictionPolicy
{
    EVICT_FIFO,
    EVICT_LRU,
    EVICT_LFU
};

// how cache levels agree on the value of a shared address
enum CoherencyProtocol
{
    COHERENCY_NONE,
    COHERENCY_SNOOP,
    COHERENCY_DIRECTORY
};

// config of a single cache level, levels 1 and 2 are per-HART,
// level 3 is shared across the whole machine
struct CacheConfig
{
    CacheType type;
    uint32_t ways_exponent;  // only matters when type is set-associative
    uint64_t size;           // in bytes
    uint32_t block_exponent; // 1 << block_exp bytes
    WritePolicy write_policy;
    EvictionPolicy eviction_policy;

    CacheConfig()
        : type(CACHE_DIRECT_MAPPED),
          ways_exponent(0),
          size(0),
          block_exponent(0),
          write_policy(WRITE_THROUGH),
          eviction_policy(EVICT_FIFO)
    {
    }
};

struct MachineConfig
{
    std::string config_file; // -f, default is empty when no file given
    std::string input_file;  // -i, this is for the ELF file, if not given it is an error
    std::string output_file; // -o, puts output to a file, if just a single dash (-) stdout

    // extensions
    bool rv32m_enabled;   // -m, on by default (RV32M instructions enabled), off = RV32M instructions cause illegal instruction if used
    bool rv32a_enabled;   // -a, on by default (RV32A instructions enabled), off = RV32A instructions cause illegal instruction if used
    uint64_t memory_size; // -mem in bytes, default is 1M
    uint32_t hart_count;  // -harts, 1-16
    uint64_t frequency;   // -hz, hertz

    uint32_t cache_levels;       // -cL, 0-3
    CoherencyProtocol coherency; // -cC
    CacheConfig l1_cache;        // -c1, -cS1, -cB1, -cW1, -cE1
    CacheConfig l2_cache;        // -c2, -cS2, -cB2, -cW2, -cE2
    CacheConfig l3_cache;        // -c3, -cS3, -cB3, -cW3, -cE3

    uint32_t bp_rows;            // -bp, rows in the branch target buffer, 0 disables
    uint32_t bp_default;         // -bpD, initial 2-bit history on a comp miss
    bool mmu_enabled;            // -mmu, off means satp register is 0
    uint32_t tlb_slots;          // -tlb, 0 disables the TLB
    EvictionPolicy tlb_eviction; // -tlbE

    MachineConfig()
        : config_file(""),
          input_file(""),
          output_file("-"),
          rv32m_enabled(true),
          rv32a_enabled(true),
          memory_size(1048576),
          hart_count(4),
          frequency(100),
          cache_levels(3),
          coherency(COHERENCY_SNOOP),
          l1_cache(),
          l2_cache(),
          l3_cache(),
          bp_rows(64),
          bp_default(0),
          mmu_enabled(true),
          tlb_slots(8),
          tlb_eviction(EVICT_LRU)

    {
        l1_cache.type = CACHE_DIRECT_MAPPED;
        l1_cache.size = 1024;
        l1_cache.block_exponent = 4;
        l1_cache.write_policy = WRITE_THROUGH;
        l1_cache.eviction_policy = EVICT_FIFO;

        l2_cache.type = CACHE_SET_ASSOCIATIVE;
        l2_cache.ways_exponent = 3;
        l2_cache.size = 2048;
        l2_cache.block_exponent = 5;
        l2_cache.write_policy = WRITE_THROUGH;
        l2_cache.eviction_policy = EVICT_LRU;

        l3_cache.type = CACHE_FULLY_ASSOCIATIVE;
        l3_cache.size = 4096;
        l3_cache.block_exponent = 6;
        l3_cache.write_policy = WRITE_BACK;
        l3_cache.eviction_policy = EVICT_LFU;
    }
};

/**
 * Builds the map of configuration keys, each set to its default value.
 *
 * Keys are the switch names without the leading dash, matching the way
 * they appear in a configuration file.
 */

std::map<std::string, std::string> default_config_map()
{
    std::map<std::string, std::string> config;

    config["f"] = "";
    config["i"] = "";
    config["o"] = "-";
    config["m"] = "on";
    config["a"] = "on";
    config["mem"] = "1M";
    config["harts"] = "4";
    config["hz"] = "100";

    config["cL"] = "3";
    config["cC"] = "snoop";

    config["c1"] = "dm";
    config["cS1"] = "1K";
    config["cB1"] = "4";
    config["cW1"] = "wt";
    config["cE1"] = "fifo";

    config["c2"] = "sa,3";
    config["cS2"] = "2K";
    config["cB2"] = "5";
    config["cW2"] = "wt";
    config["cE2"] = "lru";

    config["c3"] = "fa";
    config["cS3"] = "4K";
    config["cB3"] = "6";
    config["cW3"] = "wb";
    config["cE3"] = "lfu";

    config["bp"] = "64";
    config["bpD"] = "0";
    config["mmu"] = "on";
    config["tlb"] = "8";
    config["tlbE"] = "lru";

    return config;
}