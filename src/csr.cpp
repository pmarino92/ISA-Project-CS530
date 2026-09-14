/**
 * Name: Philip Marino
 * Date: September 13, 2026
 * Synopsis: The CSRFile class, holding the control and status registers
 *           belonging to a single HART. All access goes through the
 *           read/write API so that each register's access rules are
 *           enforced in one place: every register except satp is read
 *           only and discards writes, and satp itself discards writes
 *           when the MMU is turned off.
 */

#pragma once

#include <chrono>
#include <cstdint>

// The 12-bit addresses of the control and status registers this machine implements.
const uint16_t CSR_MHARTID = 0xF14;
const uint16_t CSR_SATP = 0x180;
const uint16_t CSR_TIME = 0xC01;
const uint16_t CSR_TIMEH = 0xC81;
const uint16_t CSR_CYCLE = 0xC00;
const uint16_t CSR_CYCLEH = 0xC80;
const uint16_t CSR_INSTRET = 0xC02;
const uint16_t CSR_INSTRETH = 0xC82;

class CSRFile
{
public:
    CSRFile(uint32_t hart_id, bool mmu_enabled)
        : mhartid(hart_id),
          satp(0),
          cycle(0),
          instret(0),
          mmu_on(mmu_enabled)
    {
    }

    /*
     * Reads the CSR at the given number
     *
     * Returns false when the number names a register
     * this machine does not implement
     */
    bool read(uint16_t number, uint32_t &value) const
    {
        if (number == CSR_MHARTID)
        {
            value = mhartid;
            return true;
        }

        if (number == CSR_SATP)
        {
            value = satp;
            return true;
        }

        // The counters are held as one 64-bit value each, so the low and
        // high halves are sliced out of the same number.
        if (number == CSR_TIME)
        {
            value = low_half(unix_time());
            return true;
        }

        if (number == CSR_TIMEH)
        {
            value = high_half(unix_time());
            return true;
        }

        if (number == CSR_CYCLE)
        {
            value = low_half(cycle);
            return true;
        }

        if (number == CSR_CYCLEH)
        {
            value = high_half(cycle);
            return true;
        }

        if (number == CSR_INSTRET)
        {
            value = low_half(instret);
            return true;
        }

        if (number == CSR_INSTRETH)
        {
            value = high_half(instret);
            return true;
        }

        return false;
    }

    /**
     * Writes the CSR at the given number
     *
     * SATP is only one writable and only while MMU is turned on.
     * Writes to any RO register is discarded
     *
     * Returns false when the number names a register
     * this machine does not implement
     */
    bool write(uint16_t number, uint32_t value)
    {
        if (number == CSR_SATP)
        {
            // With the MMU off the register is hardwired to zero, so the
            // write goes nowhere but is not an error.
            if (mmu_on)
            {
                satp = value;
            }

            return true;
        }

        if (is_implemented(number))
        {
            return true; // every other register is read only and discards the write
        }

        return false;
    }

private:
    uint32_t mhartid;
    uint32_t satp;
    uint64_t cycle;
    uint64_t instret;
    bool mmu_on;

    bool is_implemented(uint16_t number) const
    {
        return number == CSR_MHARTID || number == CSR_SATP ||
               number == CSR_TIME || number == CSR_TIMEH ||
               number == CSR_CYCLE || number == CSR_CYCLEH ||
               number == CSR_INSTRET || number == CSR_INSTRETH;
    }

    // Seconds since the UNIX epoch, which is what the time counter holds.
    uint64_t unix_time() const
    {
        std::chrono::seconds seconds =
            std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::system_clock::now().time_since_epoch());

        return static_cast<uint64_t>(seconds.count());
    }

    uint32_t low_half(uint64_t value) const
    {
        return static_cast<uint32_t>(value & 0xFFFFFFFF);
    }

    uint32_t high_half(uint64_t value) const
    {
        return static_cast<uint32_t>(value >> 32);
    }
};