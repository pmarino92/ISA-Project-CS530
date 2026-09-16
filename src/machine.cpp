/**
 * Name: Philip Marino
 * Date: September 13, 2026
 * Synopsis: The machine's core file. A Machine owns the physical memory and the
 *           HARTs that run against it, and is built entirely from a
 *           MachineConfig, so it never sees a command line switch or a
 *           configuration file line. Each HART owns the state that
 *           belongs to it alone: its integer registers, its program
 *           counter, and its control and status registers. Memory is the
 *           only thing shared between them.
 */
#pragma once
#include "config.cpp"
#include "csr.cpp"
#include "ram.cpp"
#include "register_file.cpp"

#include <cstdint>
#include <vector>

class Hart
{
public:
    Hart(uint32_t hart_id, RAM &memory, const MachineConfig &config)
        : id(hart_id),
          pc(0),
          regs(),
          csrs(hart_id, config.mmu_enabled),
          mem(memory)
    {
    }

    uint32_t hart_id() const
    {
        return id;
    }

    // The PC is only reachable through these
    uint32_t program_counter() const
    {
        return pc;
    }

    void set_program_counter(uint32_t address)
    {
        pc = address;
    }

    // every instruction is four bytes so counter advances by four
    void advance_program_counter()
    {
        pc += 4;
    }

    RegisterFile &registers()
    {
        return regs;
    }

    const RegisterFile &registers() const
    {
        return regs;
    }

    CSRFile &control_registers()
    {
        return csrs;
    }

    const CSRFile &control_registers() const
    {
        return csrs;
    }

    RAM &memory()
    {
        return mem;
    }

private:
    uint32_t id;
    uint32_t pc;
    RegisterFile regs;
    CSRFile csrs;

    RAM &mem;
};

class Machine
{
public:
    explicit Machine(const MachineConfig &config)
        : mem(config.memory_size)
    {
        // reserve first so vector never reallocates
        harts.reserve(config.hart_count);
        for (uint32_t i = 0; i < config.hart_count; i += 1)
        {
            harts.emplace_back(i, mem, config);
        }
    }

    uint32_t hart_count() const
    {
        return static_cast<uint32_t>(harts.size());
    }

    Hart &hart(uint32_t index)
    {
        return harts[index];
    }

    const Hart &hart(uint32_t index) const
    {
        return harts[index];
    }

    RAM &memory()
    {
        return mem;
    }

    const RAM &memory() const
    {
        return mem;
    }

private:
    RAM mem;
    std::vector<Hart> harts;
};