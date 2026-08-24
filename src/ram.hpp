/**
 * Name: Philip Marino
 * Date: August 24, 2026
 * Synopsis: Interface for the RAM class, the virtual machine's physical memory
 */
#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>

class RAM
{
public:
    explicit RAM(std::size_t size); // gonna use explicit here to avoid type conversions

    std::size_t size() const;

private:
    std::vector<uint8_t> mem;
};
