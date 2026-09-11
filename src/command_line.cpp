/**
 * Name: Philip Marino
 * Date: September 11, 2026
 * Synopsis: Parser for the command line switches. Switches are matched as
 *           whole tokens so that a switch which is a prefix of another,
 *           such as -m against -mem, cannot be confused for it. The file
 *           switch is found in a separate pass so the configuration file
 *           can be read before the rest of the switches are applied on
 *           top of it.
 */

#pragma once

#include <cstdint>
#include <map>
#include <string>

/*
 * Finds the -f switch without applying any other switch.
 */
bool find_config_file_switch(int32_t argc, char *argv[],
                             std::string &path, std::string &error)
{
    path = "";
    for (int32_t i = 1; i < argc; i += 1)
    {
        std::string argument = argv[i];
        if (argument != "-f")
        {
            continue;
        }

        if (i + 1 >= argc)
        {
            error = "switch -f is missing config file name.";
            return false;
        }

        path = argv[i + 1];
        i += 1;
    }

    return true;
}

/*
 * Applies the command line switches to the existing config map.
 * Each switch found here overwrites the value in the map, so command line
 * takes precedence over both config file and default value.
 */

bool parse_command_line(int32_t argc, char *argv[], std::map<std::string, std::string> &config, std::string &error)
{
    for (int32_t i = 1; i < argc; i += 1)
    {
        std::string argument = argv[i];

        if (argument.empty() || argument[0] != '-')
        {
            error = "unexpected argument \"" + argument + "\"";
            return false;
        }

        std::string key = argument.substr(1); // key is the switch with leading dash removed
        if (config.count(key) == 0)
        {
            error = "unknown switch \"" + argument + "\"";
            return false;
        }

        if (i + 1 >= argc)
        {
            error = "switch \"" + argument + "\" is missing its value";
            return false;
        }

        config[key] = argv[i + 1];
        i += 1;
    }
    return true;
}
