/**
 * Name: Philip Marino
 * Date: August 24, 2026
 * Synopsis: The implementation of the RAM class which represents the machine's physical memory.
 * Allocates exactly the number of bytes requested by the mem flag with the physical address serving as the index.
 * Memory is left uninitialized at construction.
 */

#pragma once

#include <cstdint>
#include <memory>

class RAM
{
public:
    explicit RAM(uint64_t size)
        : mem(new uint8_t[size]),
          bytes(size)
    {
    }

    uint64_t size() const
    {
        return bytes;
    }

    /*
     * Reads 1, 2, or 4 bytes starting at the given address
     * Bytes are assembled in little-endian so byte at the address itself
     * is the least significant.
     * Returns false without touching value when the size is NOT 1, 2, or 4
     * or when the access would run past end of memory.
     */
    bool read(uint32_t address, uint32_t access_bytes, uint32_t &value) const
    {
        if (!is_valid_access(address, access_bytes))
        {
            return false;
        }

        // assemble bytes little endian
        // byte at address itself is least significant each later bytes shifts 8 bits higher
        uint32_t result = 0;
        for (uint32_t i = 0; i < access_bytes; i += 1)
        {
            // cast first so the byte has room to shift
            // a uint8_t shifted left by 24 would overflow to zero
            result = result | (static_cast<uint32_t>(mem[address + i]) << (i * 8));
        }

        value = result;
        return true;
    }

    /**
     * Writes the low one, two, or four bytes of a value starting at the
     * given address.
     *
     * Again, the bytes are laid down little-endian, so the least significant
     * byte lands at the address itself. Returns false without writing
     * anything when the size is not 1, 2, or 4, or when the access would
     * run past the end of memory.
     */
    bool write(uint32_t address, uint32_t access_bytes, uint32_t value)
    {
        if (!is_valid_access(address, access_bytes))
        {
            return false;
        }

        // lay the bytes down little-endian, pulling each one out of the
        // value by shifting it down and masking off everything above it
        for (uint32_t i = 0; i < access_bytes; i += 1)
        {
            mem[address + i] = static_cast<uint8_t>((value >> (i * 8)) & 0xFF);
        }

        return true;
    }
    /*
     * Writes a block of bytes at the given address.
     * Used by the ELF loader to copy a segment from the file into memory.
     */
    bool write_block(uint32_t address, const uint8_t *source, uint32_t length)
    {
        // nothing to copy
        if (length == 0)
        {
            return true;
        }

        if (source == nullptr)
        {
            return false;
        }

        if (!is_in_bounds(address, length))
        {
            return false;
        }

        for (uint32_t i = 0; i < length; i += 1)
        {
            mem[address + i] = source[i];
        }
        return true;
    }
    /*
     * Sets a length of bytes to zero. How .bss gets its zeros, since memory starts uninitialized.
     *
     */
    bool zero_block(uint32_t address, uint32_t length)
    {
        if (length == 0)
        {
            return true;
        }

        if (!is_in_bounds(address, length))
        {
            return false;
        }

        for (uint32_t i = 0; i < length; i += 1)
        {
            mem[address + i] = 0;
        }

        return true;
    }

private:
    std::unique_ptr<uint8_t[]> mem;
    uint64_t bytes;

    // access must be 1, 2, or 4 bytes and sit entirely inside allocation
    bool is_valid_access(uint32_t address, uint32_t access_bytes) const
    {
        if (access_bytes != 1 && access_bytes != 2 && access_bytes != 4)
        {
            return false;
        }

        return is_in_bounds(address, access_bytes);
    }

    // checked in 64 bits so that address near the top of the address space
    // can't wrap around and appear to be in bounds
    bool is_in_bounds(uint32_t address, uint32_t length) const
    {
        uint64_t last = static_cast<uint64_t>(address) + length;
        return last <= bytes;
    }
};