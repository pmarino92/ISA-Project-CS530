/**
 * Name: Philip Marino
 * Date: August 31, 2026
 * Synopsis: The RegisterFile class, holding the thirty-two 32-bit integer
 *           registers belonging to each HART. All access goes through
 *           the read/write API so the hardwired behavior of x0 is enforced
 *           in one place: reads of x0 always return 0 and writes to x0 are
 *           thrown out.
 */

#pragma once

#include <array>
#include <cstdint>

class RegisterFile
{
public:
    RegisterFile()
        : regs{}
    {
    }

    // Reads register x[index]. Reading x0 always returns 0, try to write to it and it will be discarded
    uint32_t read(uint32_t index) const
    {
        if (index == 0)
        {
            return 0;
        }

        return regs[index];
    }

    // Writes value into register x[index], again writes to x0 are discarded
    void write(uint32_t index, uint32_t value)
    {
        if (index == 0)
        {
            return;
        }

        regs[index] = value;
    }

private:
    std::array<uint32_t, 32> regs; // 32x32-bit register file that each HART will receive
};
