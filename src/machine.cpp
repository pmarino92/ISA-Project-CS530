/**
 * Name: Philip Marino
 * Date: November 13, 2026
 * Synopsis: The machine's core file. A Machine owns the physical memory,
 *           the shared level 3 cache, the coherency bus, and the HARTs
 *           that run against them. Each HART owns the state that belongs
 *           to it alone: its registers, its program counter, its control
 *           and status registers, its own two cache levels, and the seam
 *           every one of its memory accesses goes through.
 */

#pragma once

#include "cache.cpp"
#include "coherency.cpp"
#include "config.cpp"
#include "csr.cpp"
#include "memory_seam.cpp"
#include "mmu.cpp"
#include "ram.cpp"
#include "register_file.cpp"

#include <cstdint>
#include <memory>
#include <vector>

// why a HART stopped. these are the values hart_status reports
enum ParkReason
{
    PARK_RUNNING = 0,
    PARK_STOP_HART = 1,
    PARK_STORE_PAGE_FAULT = 2,
    PARK_LOAD_PAGE_FAULT = 3,
    PARK_FETCH_PAGE_FAULT = 4,
    PARK_ILLEGAL_INSTRUCTION = 5,
    PARK_ACCESS_FAULT = 6
};

class Hart
{
public:
    // l3 is the shared cache this HART's own levels fall through to, or
    // null when the machine has fewer than three levels. bus is the
    // coherency bus this HART's level 1 answers snoops on
    Hart(uint32_t hart_id, RAM &memory, Cache *l3, CoherencyBus *bus,
         const MachineConfig &config)
        : id(hart_id),
          pc(0),
          regs(),
          csrs(hart_id, config.mmu_enabled),
          mem(memory),
          l2(),
          l1(),
          mmu(),
          seam(),
          parked(false),
          reason(PARK_RUNNING)
    {
        // the levels are built from the bottom up, since each one needs
        // the one below it
        Cache *below = l3;

        if (config.cache_levels >= 2)
        {
            l2.reset(new Cache(config.l2_cache, memory, below, LATENCY_L2));
            below = l2.get();
        }

        if (config.cache_levels >= 1)
        {
            l1.reset(new Cache(config.l1_cache, memory, below, LATENCY_L1));
            below = l1.get();

            // level 1 is what signs up with the bus, and a snoop that
            // reaches it carries on into this HART's private level 2
            if (bus != 0)
            {
                bus->attach(l1.get());
            }
        }

        // below is now the highest level there is, or null with no cache
        mmu.reset(new MMU(memory, below, csrs, config.mmu_enabled,
                          config.tlb_slots, config.tlb_eviction, bus));

        seam.reset(new MemorySeam(memory, below, *mmu, bus));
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

    // every memory access a stage makes goes through here
    MemorySeam &memory_seam()
    {
        return *seam;
    }

    MMU &translator()
    {
        return *mmu;
    }

    // this HART's level 1 cache, or null when caching is off
    Cache *level_one()
    {
        return l1.get();
    }

    // a parked HART freezes its PC and fetches NOPs until something
    // starts it again
    bool is_parked() const
    {
        return parked;
    }

    ParkReason park_reason() const
    {
        return reason;
    }

    // the first reason to park is the one that sticks, since whatever
    // happens after is a consequence of being parked
    void park(ParkReason why)
    {
        if (parked)
        {
            return;
        }

        parked = true;
        reason = why;
    }

    void unpark()
    {
        parked = false;
        reason = PARK_RUNNING;
    }

private:
    uint32_t id;
    uint32_t pc;
    RegisterFile regs;
    CSRFile csrs;

    RAM &mem;

    // level 2 is declared first since level 1 points at it
    std::unique_ptr<Cache> l2;
    std::unique_ptr<Cache> l1;

    std::unique_ptr<MMU> mmu;
    std::unique_ptr<MemorySeam> seam;

    bool parked;
    ParkReason reason;
};

class Machine
{
public:
    explicit Machine(const MachineConfig &config)
        : mem(config.memory_size),
          bus(config.coherency),
          l3(),
          harts()
    {
        // level 3 is shared, so the machine owns it rather than any one
        // HART
        if (config.cache_levels >= 3)
        {
            l3.reset(new Cache(config.l3_cache, mem, 0, LATENCY_L3));
            l3->mark_shared();
        }

        // each HART holds references into itself, so the vector holds
        // pointers rather than moving them around
        harts.reserve(config.hart_count);

        for (uint32_t i = 0; i < config.hart_count; i += 1)
        {
            harts.push_back(std::unique_ptr<Hart>(
                new Hart(i, mem, l3.get(), &bus, config)));
        }
    }

    uint32_t hart_count() const
    {
        return static_cast<uint32_t>(harts.size());
    }

    Hart &hart(uint32_t index)
    {
        return *harts[index];
    }

    const Hart &hart(uint32_t index) const
    {
        return *harts[index];
    }

    RAM &memory()
    {
        return mem;
    }

    const RAM &memory() const
    {
        return mem;
    }

    // the shared level, or null when the machine has fewer than three
    Cache *shared_cache()
    {
        return l3.get();
    }

    CoherencyBus &coherency_bus()
    {
        return bus;
    }

private:
    RAM mem;

    // declared before the caches, since every level 1 registers with it
    CoherencyBus bus;

    std::unique_ptr<Cache> l3;
    std::vector<std::unique_ptr<Hart>> harts;
};