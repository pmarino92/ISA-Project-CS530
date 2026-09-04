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

struct MachineConfig
{
    std::string config_file; // -f, default is empty when no file given
    std::string input_file;  // -i, this is for the ELF file, if not given it is an error
    std::string output_file; // -o, puts output to a file, if just a single dash (-) stdout

    // extensions
    bool rv32m_enabled;   // -m, on by default (RV32M instructions enabled), off = RV32M instructions cause illegal instruction if used
    bool rv32a_enabled;   // -a, on by default (RV32A instructions enabled), off = RV32A instructions cause illegal instruction if used
    uint64_t memory_size; // -mem in bytes, default is 1M

    MachineConfig()
        : config_file(""),
          input_file(""),
          output_file("-"),
          rv32m_enabled(true),
          rv32a_enabled(true),
          memory_size(1048576)
    {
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

    config["f"] = "",
    config["i"] = "",
    config["o"] = "-",
    config["m"] = "on",
    config["a"] = "on",
    config["mem"] = "1M";

    return config;
}