/**
 * Name: Philip Marino
 * Date: September 11, 2026
 * Synopsis: Ties the configuration layers together in precedence order.
 *           Defaults are put in first, the configuration file named by -f
 *           overwrites them, and the command line switches overwrite that.
 *           The file switch is located in its own pass beforehand, since
 *           the file has to be read before the switches can be applied on
 *           top of it.
 */

#pragma once

#include "config.cpp"
#include "config_file.cpp"
#include "command_line.cpp"
#include "config_convert.cpp"

#include <cstdint>
#include <map>
#include <string>

/**
 * Builds a validated MachineConfig from the command line.
 *
 * Applies, in order: the default value of every key, then whatever a
 * configuration file specifies, then whatever the command line specifies.
 * A value given in two places takes the one from the later layer.
 *
 * Returns true when the configuration resolved and every value was valid.
 * Returns false on the first fatal condition and writes a message into
 * error.
 */

bool resolve_config(int32_t argc, char *argv[],
                    MachineConfig &out,
                    std::string &error)
{
    // every key at its default.
    std::map<std::string, std::string> config = default_config_map();

    // The file switch has to be read before the file can be, so it gets
    // its own pass over the command line.
    std::string config_path;
    if (!find_config_file_switch(argc, argv, config_path, error))
    {
        return false;
    }

    // the configuration file, if one was named.
    if (!config_path.empty())
    {
        if (!parse_config_file(config_path, config, error))
        {
            return false;
        }
    }

    // the command line switches.
    if (!parse_command_line(argc, argv, config, error))
    {
        return false;
    }

    // Everything is resolved, so validate and convert exactly once.
    return convert_config(config, out, error);
}