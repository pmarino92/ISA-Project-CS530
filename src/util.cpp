/**
 * Name: Philip Marino
 * Date: August 25, 2026
 * Synopsis: Shared utility functions used by the configuration file.
 *           Provides the size-suffix parser that converts strings such as
 *           "1234567", "1K", "1M", and "1G" into a byte count, as well as
 *           the sign extension function used to widen instruction immediates to 32 bits.
 */

#pragma once

#include <cstdint>
#include <string>

static const uint64_t MAX_SIZE = 4294967296UL; // one past largest 32 bit address space
static const uint64_t MAX_HZ = 4294967295ULL;  // largest frequency that fits in 32 bits

/**
 * This function parses size string into a byte count.
 *
 * Accepts a decimal number with the an option K, M, G suffix. A plain number is taken as a count of bytes.
 * Returns true on success and write the byte count to out.
 * Returns false on bad input or value that overflows MAX_SIZE.
 */

bool parse_size(const std::string &argument, uint64_t &out)
{
    if (argument.empty())
    {
        return false;
    }

    // Splits the number from the suffix -> 512MB to "512" "MB"
    uint32_t length = static_cast<uint32_t>(argument.size());
    uint32_t digit_count = 0;
    for (uint32_t i = 0; i < length; i += 1)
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

    uint32_t suffix_len = argument.size() - digit_count;
    if (suffix_len > 1)
    {
        return false;
    }

    // Convert KMG to an actual number of bytes
    uint64_t multiplier = 1;
    if (suffix_len == 1)
    {
        char suffix = argument[digit_count];
        if (suffix == 'K' || suffix == 'k')
        {
            multiplier = 1024ULL;
        }
        else if (suffix == 'M' || suffix == 'm')
        {
            multiplier = 1024ULL * 1024ULL;
        }
        else if (suffix == 'G' || suffix == 'g')
        {
            multiplier = 1024ULL * 1024ULL * 1024ULL;
        }
        else
        {
            return false;
        }
    }

    // Accumulate the digits, checking if greater than MAX_SIZE along the way
    uint64_t value = 0;
    for (uint32_t i = 0; i < digit_count; i += 1)
    {
        uint64_t digit = argument[i] - '0';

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

/**
 * This function parses a frequency string into a count of hertz.
 *
 * Accepts a decimal number with the an optional K, M, G suffix.
 * Returns true on success and write the frequency to out.
 * Returns false on bad input or value that overflows MAX_HZ.
 */
bool parse_frequency(const std::string &argument, uint64_t &out)
{
    if (argument.empty())
    {
        return false;
    }

    // splits number from the suffix e.g. 100M = "100" "M"
    uint32_t length = static_cast<uint32_t>(argument.size());
    uint32_t digit_count = 0;
    for (uint32_t i = 0; i < length; i += 1)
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

    uint32_t suffix_len = length - digit_count;
    if (suffix_len > 1)
    {
        return false; // if it's larger than a single letter then that is not allowed of course
    }

    // convert KMG to a number of hertz
    uint32_t multiplier = 1;
    if (suffix_len == 1)
    {
        char suffix = argument[digit_count];
        if (suffix == 'K' || suffix == 'k')
        {
            multiplier = 1000ULL;
        }
        else if (suffix == 'M' || suffix == 'm')
        {
            multiplier = 1000ULL * 1000ULL;
        }
        else if (suffix == 'G' || suffix == 'g')
        {
            multiplier = 1000ULL * 1000ULL * 1000ULL;
        }
        else
        {
            return false;
        }
    }

    // accumulate the digits, error checking its not larger than MAX_HZ along the way
    uint64_t value = 0;
    for (uint32_t i = 0; i < digit_count; i += 1)
    {
        uint64_t digit = argument[i] - '0';

        if (value > (MAX_HZ - digit) / 10)
        { // divide here because we're about to multiply by 10 below
            return false;
        }

        value = value * 10 + digit;
    }

    // going to apply the multiplier here so checking for overflow once again
    if (multiplier > 1 && value > MAX_HZ / multiplier)
    {
        return false;
    }

    value = value * multiplier;

    if (value > MAX_HZ)
    {
        return false;
    }

    out = value;
    return true;
}

/**
 * This function widens a value to 32 bits by replicating its sign bit.
 *
 * The sign_bit parameter is the bit index of the sign, not a bit count.
 * For example, an I-type immediate is 12 bits wide, so its sign bit index is 11.
 *
 * Bits above the sign bit are thrown out before extending, so a caller
 * passing a bad value gets the same result as one passing a clean one.
 *
 */

uint32_t sign_extend(uint32_t value, uint32_t sign_bit)
{
    uint32_t mask = 1u << sign_bit; // put a single 1 bit at the sign position

    // clear every bit above the sign bit. When sign_bit is at index 31 this wraps
    // to an all-ones mask.
    value = value & ((mask << 1) - 1);

    // flip the sign bit, then subtract the mask. A set sign bit ends up
    // subtracted twice, which is the two's complement correction. A clear
    // sign bit is added then subtracted, leaving the value alone.
    return (value ^ mask) - mask;
}
