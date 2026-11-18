/**
 * Name: Philip Marino
 * Date: November 13, 2026
 * Synopsis: The one path every memory access goes through. A virtual
 *           address is translated by the MMU, the coherency bus is told
 *           what is about to happen so other HARTs do not keep stale
 *           copies, and then the physical address goes to the cache
 *           hierarchy. Every access reports how many cycles it took and
 *           what went wrong when something did.
 */

#pragma once

#include "cache.cpp"
#include "coherency.cpp"
#include "mmu.cpp"
#include "ram.cpp"

#include <cstdint>
#include <mutex>

// how an access turned out
enum SeamResult
{
    SEAM_OK,
    SEAM_PAGE_FAULT,
    SEAM_ACCESS_FAULT
};

class MemorySeam
{
public:
    // top_cache is the highest cache level, or null when caching is off.
    // bus is the coherency bus, or null when there is nothing to keep in
    // step
    MemorySeam(RAM &memory, Cache *top_cache, MMU &translator, CoherencyBus *coherency)
        : mem(memory),
          cache(top_cache),
          mmu(translator),
          bus(coherency)
    {
    }

    SeamResult read(uint32_t address, uint32_t width, AccessKind kind,
                    uint32_t &value, uint32_t &latency)
    {
        // the whole access, walk and snoops included, is one transaction
        std::unique_lock<std::mutex> hold = serialize();

        latency = 0;

        uint32_t physical = 0;
        SeamResult translated = translate(address, kind, physical, latency);

        if (translated != SEAM_OK)
        {
            return translated;
        }

        if (cache == 0)
        {
            latency += LATENCY_MEMORY;

            if (!mem.read(physical, width, value))
            {
                return SEAM_ACCESS_FAULT;
            }

            return SEAM_OK;
        }

        // a line already here needs nothing from the bus
        bool had_it = cache->contains(physical);
        bool elsewhere = false;

        if (!had_it && bus != 0)
        {
            elsewhere = bus->read_request(cache, physical);
        }

        uint32_t cache_latency = 0;

        if (!cache->read(physical, width, value, cache_latency))
        {
            return SEAM_ACCESS_FAULT;
        }

        latency += cache_latency;

        // a line somebody else also holds is shared rather than exclusive
        if (!had_it && elsewhere)
        {
            cache->set_state(physical, LINE_SHARED);
        }

        return SEAM_OK;
    }

    SeamResult write(uint32_t address, uint32_t width, AccessKind kind,
                     uint32_t value, uint32_t &latency)
    {
        std::unique_lock<std::mutex> hold = serialize();

        latency = 0;

        uint32_t physical = 0;
        SeamResult translated = translate(address, kind, physical, latency);

        if (translated != SEAM_OK)
        {
            return translated;
        }

        if (cache == 0)
        {
            latency += LATENCY_MEMORY;

            if (!mem.write(physical, width, value))
            {
                return SEAM_ACCESS_FAULT;
            }

            return SEAM_OK;
        }

        // every other copy goes away before the write lands
        if (bus != 0)
        {
            bus->write_request(cache, physical);
        }

        uint32_t cache_latency = 0;

        if (!cache->write(physical, width, value, cache_latency))
        {
            return SEAM_ACCESS_FAULT;
        }

        latency += cache_latency;
        return SEAM_OK;
    }

    MMU &translator()
    {
        return mmu;
    }

private:
    RAM &mem;
    Cache *cache;
    MMU &mmu;
    CoherencyBus *bus;

    // takes the bus's lock when there is a bus, so no other HART's access
    // can start until this one is done
    std::unique_lock<std::mutex> serialize()
    {
        if (bus == 0)
        {
            return std::unique_lock<std::mutex>();
        }

        return std::unique_lock<std::mutex>(bus->serialization_point());
    }

    // a walk that has to read page tables costs time of its own
    SeamResult translate(uint32_t address, AccessKind kind,
                         uint32_t &physical, uint32_t &latency)
    {
        uint32_t walk_latency = 0;
        TranslationResult result = mmu.translate(address, kind, physical, walk_latency);

        latency += walk_latency;

        if (result == TRANSLATE_PAGE_FAULT)
        {
            return SEAM_PAGE_FAULT;
        }

        if (result == TRANSLATE_ACCESS_FAULT)
        {
            return SEAM_ACCESS_FAULT;
        }

        return SEAM_OK;
    }
};