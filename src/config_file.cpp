/**
 * Name: Philip Marino
 * Date: September 6, 2026
 * Synopsis: Parser for the configuration file named by the -f switch.
 *           Reads key/value pairs into an existing configuration map,
 *           overwriting whatever each key held before. Comments, blank
 *           lines, and whitespace-only lines are ignored. An unknown key,
 *           an excluded key, or a key with no value is a fatal error.
 */
#pragma once

#include <fstream>
#include <map>
#include <string>

/**
 * Returns true when the given key is f, i, o on the command line
 *
 * The file itself, the ELF, and the output destination.
 */

bool is_excluded_key(const std::string &key)
{
    return key == "f" || key == "i" || key == "o";
}

/*
 * Removes a comment from the line, everything from first pound sign to the end of the line is dropped.
 */

std::string strip_comment(const std::string &line)
{
    std::string::size_type pound = line.find("#"); // find the first occurrence of the # symbol

    // checks if the # was not found in the line
    if (pound == std::string::npos)
    {
        return line; // no pound sign so just return the line
    }

    // extract and return a substring starting from index 0
    // excludes the position of the # discarding it and everything with it
    return line.substr(0, pound);
}

/*
 * Removes leading and trailing spaces/tabs from a line
 */

std::string trim(const std::string &text)
{
    std::string::size_type first = text.find_first_not_of(" \t\r");

    if (first == std::string::npos)
    {
        return "";
    }
    std::string::size_type last = text.find_last_not_of(" \t\r");

    return text.substr(first, last - first + 1);
}

/**
 * Reads a configuration file into an existing configuration map.
 *
 * The map already holds every valid key with its default
 * value, which is what makes an unknown key detectable. Each key found in
 * the file overwrites the value already in the map, so a key appearing
 * more than once takes the value of its last appearance.
 *
 * Returns true when the whole file parsed. Returns false on the first
 * fatal condition and writes a message naming the line into error.
 */

bool parse_config_file(const std::string &path,
                       std::map<std::string, std::string> &config,
                       std::string &error)
{
    std::ifstream file(path.c_str());
    if (!file.is_open())
    {
        error = "cannot open configuration file: " + path;
        return false;
    }

    std::string line;
    uint32_t line_number = 0;
    while (std::getline(file, line))
    {
        line_number += 1;

        // remove comments first
        std::string content = trim(strip_comment(line));
        if (content.empty())
        {
            continue;
        }

        // key runs up to the first whitespace, and the value is
        // whatever follows once that whitespace is trimmed
        std::string::size_type split = content.find_first_of(" \t");

        if (split == std::string::npos)
        {
            error = "line " + std::to_string(line_number) + ": key \"" + content + "\" has no value";
            return false;
        }

        std::string key = content.substr(0, split);
        std::string value = trim(content.substr(split));

        if (value.empty()) // if value isnt there that's an error
        {
            error = "line " + std::to_string(line_number) + ": key \"" + key + "\" has no value";
            return false;
        }

        if (is_excluded_key(key)) // cant put f, i, or o in config file only command line
        {
            error = "line " + std::to_string(line_number) + ": key \"" + key + "\" cannot be set in a configuration file";
            return false;
        }

        if (config.count(key) == 0) // if key isnt in map that's an error
        {
            error = "line " + std::to_string(line_number) + ": unknown key \"" + key + "\"";
            return false;
        }

        config[key] = value; // set the value of the key overwriting its default
    }

    return true;
}