/**
 * Name: Philip Marino
 * Date: August 25, 2026
 * Synopsis: Shared utility functions used by the configuration file.
 *           Provides the size-suffix parser that converts strings such as
 *           "1234567", "1K", "1M", and "1G" into a byte count.
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

static const std::size_t MAX_SIZE = 4294967296UL; // one past largest 32 bit address space

/**
 * This function parses size string into a byte count.
 *
 * Accepts a decimal number with the an option K, M, G suffix. A plain number is taken as a count of bytes.
 * Returns true on success and write the byte count to out.
 * Returns false on bad input or value that overflows MAX_SIZE.
 */

bool parse_size(const std::string &argument, std::size_t &out)
{
    if (argument.empty())
    {
        return false;
    }

    // Splits the number from the suffix -> 512MB to "512" "MB"
    std::size_t digit_count = 0;
    for (std::size_t i = 0; i < argument.size(); i += 1)
    {
        char c = argument[i];
        if (c < '0' || c > '9')
        {
            break;
        }

        digit_count += 1;
    }

    if (digit_count == 0)
    {
        return false;
    }

    std::size_t suffix_len = argument.size() - digit_count;
    if (suffix_len > 1)
    {
        return false;
    }

    // Convert KMG to an actual number of bytes
    std::size_t multiplier = 1;
    if (suffix_len == 1)
    {
        char suffix = argument[digit_count];
        if (suffix == 'K' || suffix == 'k')
        {
            multiplier = 1024UL;
        }
        else if (suffix == 'M' || suffix == 'm')
        {
            multiplier = 1024UL * 1024UL;
        }
        else if (suffix == 'G' || suffix == 'g')
        {
            multiplier = 1024UL * 1024UL * 1024UL;
        }
        else
        {
            return false;
        }
    }

    // Accumulate the digits, checking if greater than MAX_SIZE along the way
    std::size_t value = 0;
    for (std::size_t i = 0; i < digit_count; i += 1)
    {
        std::size_t digit = static_cast<std::size_t>(argument[i] - '0');

        if (value > (MAX_SIZE - digit) / 10)
        { // divide here because we're about to multiply by 10 below
            return false;
        }

        value = value * 10 + digit; // example if 5 was provided this should just give back 5
    }

    // Going to apply the multiplier here so checking for overflow once again
    if (multiplier > 1 && value > MAX_SIZE / multiplier)
    {
        return false;
    }

    value = value * multiplier;

    if (value > MAX_SIZE)
    {
        return false;
    }

    out = value;
    return true;
}
