/**
 * Name: Philip Marino
 * Date: August 24, 2026
 * Synopsis: The actual implementation of the RAM class.
 * Allocates exactly the number of bytes requested by the mem flag.
 * Memory is left uninitialized at construction.
 */

#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>

class RAM
{
public:
    explicit RAM(std::size_t size)
        : mem(size)
    {
    }

    std::size_t size() const
    {
        return mem.size();
    }

private:
    std::vector<uint8_t> mem;
};