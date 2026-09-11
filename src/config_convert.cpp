/**
 * Name: Philip Marino
 * Date: September 11, 2026
 * Synopsis: Converts a resolved configuration map into a MachineConfig.
 *           This is where every value is validated, so that by the time
 *           the machine is handed a configuration, every field in it is
 *           good.
 */

#pragma once

#include "util.cpp"
#include "config.cpp"
#include <cstdint>
#include <map>
#include <string>

/**
 * Reads a plain decimal integer, with no suffix and no sign.
 */

static bool parse_integer(const std::string &text, uint32_t &out)
{
    if (text.empty())
    {
        return false;
    }

    uint64_t value = 0;
    for (uint32_t i = 0; i < text.size(); i += 1)
    {
        char c = text[i];
        if (c < '0' || c > '9')
        {
            return false;
        }

        value = value * 10 + (c - '0');

        if (value > 4294967295ULL)
        {
            return false;
        }
    }

    out = static_cast<uint32_t>(value);
    return true;
}

/**
 * Reads an on/off value.
 */

static bool parse_on_off(const std::string &text, bool &out)
{
    if (text == "on")
    {
        out = true;
        return true;
    }

    if (text == "off")
    {
        out = false;
        return true;
    }

    return false;
}

/**
 * Reads a cache write policy. wb for write-back or wt for write-through.
 */

static bool parse_write_policy(const std::string &text, WritePolicy &out)
{
    if (text == "wb")
    {
        out = WRITE_BACK;
        return true;
    }

    if (text == "wt")
    {
        out = WRITE_THROUGH;
        return true;
    }

    return false;
}

/**
 * Reads an eviction policy, used by both the caches and the TLB.
 */

static bool parse_eviction_policy(const std::string &text, EvictionPolicy &out)
{
    if (text == "fifo")
    {
        out = EVICT_FIFO;
        return true;
    }

    if (text == "lru")
    {
        out = EVICT_LRU;
        return true;
    }

    if (text == "lfu")
    {
        out = EVICT_LFU;
        return true;
    }

    return false;
}

/**
 * Reads a cache coherency protocol.
 */

static bool parse_coherency(const std::string &text, CoherencyProtocol &out)
{
    if (text == "none")
    {
        out = COHERENCY_NONE;
        return true;
    }

    if (text == "snoop")
    {
        out = COHERENCY_SNOOP;
        return true;
    }

    if (text == "dir")
    {
        out = COHERENCY_DIRECTORY;
        return true;
    }

    return false;
}

/**
 * Reads a cache type: dm, fa, or sa followed by a comma and the number of
 * ways expressed as an exponent of two.
 */

static bool parse_cache_type(const std::string &text, CacheType &type, uint32_t &ways_exponent)
{
    if (text == "dm")
    {
        type = CACHE_DIRECT_MAPPED;
        ways_exponent = 0;
        return true;
    }

    if (text == "fa")
    {
        type = CACHE_FULLY_ASSOCIATIVE;
        ways_exponent = 0;
        return true;
    }

    if (text.size() > 3 && text.substr(0, 3) == "sa,")
    {
        uint32_t exponent = 0;
        if (!parse_integer(text.substr(3), exponent))
        {
            return false;
        }

        // The number of ways is 1 << exponent, so an exponent past 31
        // cannot be represented.
        if (exponent > 31)
        {
            return false;
        }

        type = CACHE_SET_ASSOCIATIVE;
        ways_exponent = exponent;
        return true;
    }

    return false;
}

/**
 * Fills in one cache level from its five configuration keys.
 *
 * The level is given as a digit so the key names can be built from it,
 * since the keys for each level differ only by that digit.
 */

static bool convert_cache_level(const std::map<std::string, std::string> &config,
                                const std::string &level,
                                CacheConfig &cache,
                                std::string &error)
{
    std::string type_key = "c" + level;
    std::string size_key = "cS" + level;
    std::string block_key = "cB" + level;
    std::string write_key = "cW" + level;
    std::string evict_key = "cE" + level;

    if (!parse_cache_type(config.at(type_key), cache.type, cache.ways_exponent))
    {
        error = "invalid value for -" + type_key + ": " + config.at(type_key);
        return false;
    }

    if (!parse_size(config.at(size_key), cache.size))
    {
        error = "invalid value for -" + size_key + ": " + config.at(size_key);
        return false;
    }

    if (!parse_integer(config.at(block_key), cache.block_exponent) || cache.block_exponent > 31)
    {
        error = "invalid value for -" + block_key + ": " + config.at(block_key);
        return false;
    }

    if (!parse_write_policy(config.at(write_key), cache.write_policy))
    {
        error = "invalid value for -" + write_key + ": " + config.at(write_key);
        return false;
    }

    if (!parse_eviction_policy(config.at(evict_key), cache.eviction_policy))
    {
        error = "invalid value for -" + evict_key + ": " + config.at(evict_key);
        return false;
    }

    return true;
}

/**
 * Converts a resolved configuration map into a MachineConfig.
 *
 * The map is expected to hold every valid key, already resolved by
 * precedence. Every value is validated here, so a MachineConfig that
 * comes back from this function is safe for the machine to use without
 * further checking.
 *
 * Returns true when every value converted. Returns false on the first
 * invalid value and writes a message naming the switch into error.
 */

bool convert_config(const std::map<std::string, std::string> &config,
                    MachineConfig &out,
                    std::string &error)
{
    MachineConfig result;

    result.config_file = config.at("f");
    result.input_file = config.at("i");
    result.output_file = config.at("o");

    if (result.input_file.empty())
    {
        error = "no input ELF file given; use -i";
        return false;
    }

    if (!parse_on_off(config.at("m"), result.rv32m_enabled))
    {
        error = "invalid value for -m: " + config.at("m");
        return false;
    }

    if (!parse_on_off(config.at("a"), result.rv32a_enabled))
    {
        error = "invalid value for -a: " + config.at("a");
        return false;
    }

    if (!parse_on_off(config.at("mmu"), result.mmu_enabled))
    {
        error = "invalid value for -mmu: " + config.at("mmu");
        return false;
    }

    if (!parse_size(config.at("mem"), result.memory_size))
    {
        error = "invalid value for -mem: " + config.at("mem");
        return false;
    }

    if (!parse_frequency(config.at("hz"), result.frequency))
    {
        error = "invalid value for -hz: " + config.at("hz");
        return false;
    }

    if (!parse_integer(config.at("harts"), result.hart_count))
    {
        error = "invalid value for -harts: " + config.at("harts");
        return false;
    }

    if (result.hart_count < 1 || result.hart_count > 16)
    {
        error = "-harts must be between 1 and 16, got " + config.at("harts");
        return false;
    }

    if (!parse_integer(config.at("cL"), result.cache_levels))
    {
        error = "invalid value for -cL: " + config.at("cL");
        return false;
    }

    if (result.cache_levels > 3)
    {
        error = "-cL must be between 0 and 3, got " + config.at("cL");
        return false;
    }

    if (!parse_coherency(config.at("cC"), result.coherency))
    {
        error = "invalid value for -cC: " + config.at("cC");
        return false;
    }

    if (!convert_cache_level(config, "1", result.l1_cache, error))
    {
        return false;
    }

    if (!convert_cache_level(config, "2", result.l2_cache, error))
    {
        return false;
    }

    if (!convert_cache_level(config, "3", result.l3_cache, error))
    {
        return false;
    }

    if (!parse_integer(config.at("bp"), result.bp_rows))
    {
        error = "invalid value for -bp: " + config.at("bp");
        return false;
    }

    if (!parse_integer(config.at("bpD"), result.bp_default))
    {
        error = "invalid value for -bpD: " + config.at("bpD");
        return false;
    }

    if (result.bp_default > 3)
    {
        error = "-bpD must be between 0 and 3, got " + config.at("bpD");
        return false;
    }

    if (!parse_integer(config.at("tlb"), result.tlb_slots))
    {
        error = "invalid value for -tlb: " + config.at("tlb");
        return false;
    }

    if (!parse_eviction_policy(config.at("tlbE"), result.tlb_eviction))
    {
        error = "invalid value for -tlbE: " + config.at("tlbE");
        return false;
    }

    out = result;
    return true;
}