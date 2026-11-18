/**
 * Name: Philip Marino
 * Date: November 13, 2026
 * Synopsis: Memory Management Unit. Handles the virtual to physical address translation
 * through a two-level sv32 page table, utilizing a TLB for caching.
 * When disabled or when satp is cleared, addresses are treated as physical and no translation.
 */

#pragma once

#include "cache.cpp"
#include "coherency.cpp"
#include "csr.cpp"
#include "ram.cpp"

#include <cstdint>
#include <vector>

// what kind of access is being made, since each one checks a different
// permission bit and reports a different fault
enum AccessKind
{
    ACCESS_FETCH,
    ACCESS_LOAD,
    ACCESS_STORE
};

// how a translation turned out
enum TranslationResult
{
    TRANSLATE_OK,
    TRANSLATE_PAGE_FAULT,
    TRANSLATE_ACCESS_FAULT
};

// page table entry bit positions, from the Sv32 layout
const uint32_t PTE_VALID = 0x1;
const uint32_t PTE_READ = 0x2;
const uint32_t PTE_WRITE = 0x4;
const uint32_t PTE_EXECUTE = 0x8;
const uint32_t PTE_USER = 0x10;
const uint32_t PTE_GLOBAL = 0x20;
const uint32_t PTE_ACCESSED = 0x40;
const uint32_t PTE_DIRTY = 0x80;

// a page is 4 KiB, so the offset is the low twelve bits
const uint32_t PAGE_SHIFT = 12;
const uint32_t PAGE_SIZE = 1u << PAGE_SHIFT;
const uint32_t PAGE_OFFSET_MASK = PAGE_SIZE - 1;

// a megapage is 4 MiB, which is a leaf found at the first level
const uint32_t MEGAPAGE_SHIFT = 22;
const uint32_t MEGAPAGE_OFFSET_MASK = (1u << MEGAPAGE_SHIFT) - 1;

// satp holds the root table's page number in its low 22 bits, and the
// mode in bit 31
const uint32_t SATP_MODE_BIT = 0x80000000;
const uint32_t SATP_PPN_MASK = 0x3FFFFF;

// one remembered translation
struct TlbEntry
{
    bool valid;
    uint32_t vpn;
    uint32_t ppn;
    bool megapage;
    uint32_t flags;
    uint64_t inserted;  // FIFO
    uint64_t last_used; // LRU
    uint64_t use_count; // LFU

    TlbEntry()
        : valid(false),
          vpn(0),
          ppn(0),
          megapage(false),
          flags(0),
          inserted(0),
          last_used(0),
          use_count(0)
    {
    }
};

class MMU
{
public:
    // the cache hierarchy the walk reads page tables through, or null to
    // read memory directly
    MMU(RAM &memory, Cache *top_level, const CSRFile &control,
        bool mmu_on, uint32_t tlb_slots, EvictionPolicy policy,
        CoherencyBus *coherency = 0)
        : mem(memory),
          cache(top_level),
          csrs(control),
          enabled(mmu_on),
          eviction(policy),
          entries(tlb_slots),
          clock(0),
          bus(coherency),
          tlb_satp(0)
    {
    }

    // turns a virtual address into a physical one. latency comes back as
    // the cycles the walk cost, which is nothing on a TLB hit
    TranslationResult translate(uint32_t virtual_address, AccessKind kind,
                                uint32_t &physical_address, uint32_t &latency)
    {
        latency = 0;

        // with the MMU off or satp cleared, an address is already physical
        if (!translation_on())
        {
            physical_address = virtual_address;
            return in_bounds(physical_address) ? TRANSLATE_OK : TRANSLATE_ACCESS_FAULT;
        }

        // every translation in the TLB came from the tables satp pointed
        // at when it was walked. a new satp means new tables, so none of
        // them can be trusted any more
        uint32_t satp = 0;
        csrs.read(CSR_SATP, satp);

        if (satp != tlb_satp)
        {
            flush_all();
            tlb_satp = satp;
        }

        uint32_t vpn = virtual_address >> PAGE_SHIFT;

        TlbEntry *hit = tlb_lookup(vpn);

        if (hit != 0)
        {
            if (!permitted(hit->flags, kind))
            {
                return TRANSLATE_PAGE_FAULT;
            }

            physical_address = assemble(*hit, virtual_address);
            return in_bounds(physical_address) ? TRANSLATE_OK : TRANSLATE_ACCESS_FAULT;
        }

        TlbEntry found;
        TranslationResult walked = walk(virtual_address, kind, found, latency);

        if (walked != TRANSLATE_OK)
        {
            return walked;
        }

        tlb_insert(found);

        physical_address = assemble(found, virtual_address);
        return in_bounds(physical_address) ? TRANSLATE_OK : TRANSLATE_ACCESS_FAULT;
    }

    // throws out every remembered translation
    void flush_all()
    {
        for (uint32_t i = 0; i < entries.size(); i += 1)
        {
            entries[i].valid = false;
        }
    }

    // throws out the one covering an address
    void flush_address(uint32_t virtual_address)
    {
        uint32_t vpn = virtual_address >> PAGE_SHIFT;

        for (uint32_t i = 0; i < entries.size(); i += 1)
        {
            if (!entries[i].valid)
            {
                continue;
            }

            if (covers(entries[i], vpn))
            {
                entries[i].valid = false;
            }
        }
    }

    bool tlb_enabled() const
    {
        return entries.size() > 0;
    }

    uint32_t tlb_slots() const
    {
        return static_cast<uint32_t>(entries.size());
    }

private:
    RAM &mem;
    Cache *cache;
    const CSRFile &csrs;
    bool enabled;
    EvictionPolicy eviction;

    std::vector<TlbEntry> entries;
    uint64_t clock;

    // the bus a page table read tells about itself, or null
    CoherencyBus *bus;

    // the satp the TLB's entries were walked under
    uint32_t tlb_satp;

    // translation only happens when the machine has an MMU and software
    // has turned it on through satp
    bool translation_on() const
    {
        if (!enabled)
        {
            return false;
        }

        uint32_t satp = 0;
        csrs.read(CSR_SATP, satp);

        return (satp & SATP_MODE_BIT) != 0;
    }

    uint32_t root_table_address() const
    {
        uint32_t satp = 0;
        csrs.read(CSR_SATP, satp);

        return (satp & SATP_PPN_MASK) << PAGE_SHIFT;
    }

    bool in_bounds(uint32_t address) const
    {
        return address < mem.size();
    }

    // page table entries are read through the cache when there is one
    bool read_word(uint32_t address, uint32_t &value, uint32_t &latency)
    {
        if (cache != 0)
        {
            // a page table read is a read like any other, so another
            // HART's modified copy of the table has to come down first
            bool had_it = cache->contains(address);
            bool elsewhere = false;

            if (!had_it && bus != 0)
            {
                elsewhere = bus->read_request(cache, address);
            }

            uint32_t cache_latency = 0;
            bool ok = cache->read(address, 4, value, cache_latency);
            latency += cache_latency;

            if (ok && !had_it && elsewhere)
            {
                cache->set_state(address, LINE_SHARED);
            }

            return ok;
        }

        latency += LATENCY_MEMORY;
        return mem.read(address, 4, value);
    }

    // a leaf is any entry with one of the three permission bits set
    static bool is_leaf(uint32_t pte)
    {
        return (pte & (PTE_READ | PTE_WRITE | PTE_EXECUTE)) != 0;
    }

    // the permission an access needs
    static bool permitted(uint32_t flags, AccessKind kind)
    {
        if (kind == ACCESS_FETCH)
        {
            return (flags & PTE_EXECUTE) != 0;
        }

        if (kind == ACCESS_STORE)
        {
            return (flags & PTE_WRITE) != 0;
        }

        return (flags & PTE_READ) != 0;
    }

    // walks the two level table looking for a leaf
    TranslationResult walk(uint32_t virtual_address, AccessKind kind,
                           TlbEntry &found, uint32_t &latency)
    {
        uint32_t vpn1 = (virtual_address >> MEGAPAGE_SHIFT) & 0x3FF;
        uint32_t vpn0 = (virtual_address >> PAGE_SHIFT) & 0x3FF;

        uint32_t first_entry_address = root_table_address() + vpn1 * 4;
        uint32_t first = 0;

        if (!read_word(first_entry_address, first, latency))
        {
            return TRANSLATE_ACCESS_FAULT;
        }

        if ((first & PTE_VALID) == 0)
        {
            return TRANSLATE_PAGE_FAULT;
        }

        // a leaf at this level covers four mebibytes
        if (is_leaf(first))
        {
            // a megapage has to start on a four mebibyte boundary, so its
            // PPN[0] has to be zero
            if (((first >> 10) & 0x3FF) != 0)
            {
                return TRANSLATE_PAGE_FAULT;
            }

            if (!permitted(first, kind))
            {
                return TRANSLATE_PAGE_FAULT;
            }

            found.valid = true;
            found.vpn = virtual_address >> MEGAPAGE_SHIFT;
            found.ppn = first >> 20; // PPN[1] from bits 31:20
            found.megapage = true;
            found.flags = first;

            return TRANSLATE_OK;
        }

        uint32_t next_table = ((first >> 10) & 0x3FFFFF) << PAGE_SHIFT;
        uint32_t second_entry_address = next_table + vpn0 * 4;
        uint32_t second = 0;

        if (!read_word(second_entry_address, second, latency))
        {
            return TRANSLATE_ACCESS_FAULT;
        }

        if ((second & PTE_VALID) == 0)
        {
            return TRANSLATE_PAGE_FAULT;
        }

        // nothing below this level, so a pointer here is a fault
        if (!is_leaf(second))
        {
            return TRANSLATE_PAGE_FAULT;
        }

        if (!permitted(second, kind))
        {
            return TRANSLATE_PAGE_FAULT;
        }

        found.valid = true;
        found.vpn = virtual_address >> PAGE_SHIFT;
        found.ppn = (second >> 10) & 0x3FFFFF; // PPN[1:0] from bits 31:10
        found.megapage = false;
        found.flags = second;

        return TRANSLATE_OK;
    }

    // puts the page number and the offset back together
    static uint32_t assemble(const TlbEntry &entry, uint32_t virtual_address)
    {
        if (entry.megapage)
        {
            uint32_t offset = virtual_address & MEGAPAGE_OFFSET_MASK;
            return (entry.ppn << MEGAPAGE_SHIFT) | offset;
        }

        uint32_t offset = virtual_address & PAGE_OFFSET_MASK;
        return (entry.ppn << PAGE_SHIFT) | offset;
    }

    // true when an entry covers a virtual page number
    static bool covers(const TlbEntry &entry, uint32_t vpn)
    {
        if (entry.megapage)
        {
            return entry.vpn == (vpn >> 10);
        }

        return entry.vpn == vpn;
    }

    TlbEntry *tlb_lookup(uint32_t vpn)
    {
        for (uint32_t i = 0; i < entries.size(); i += 1)
        {
            if (!entries[i].valid)
            {
                continue;
            }

            if (covers(entries[i], vpn))
            {
                clock += 1;
                entries[i].last_used = clock;
                entries[i].use_count += 1;
                return &entries[i];
            }
        }

        return 0;
    }

    // keeps a translation, throwing out whichever entry the configured
    // policy picks when there is no room
    void tlb_insert(const TlbEntry &entry)
    {
        if (entries.size() == 0)
        {
            return;
        }

        uint32_t chosen = 0;
        bool found_empty = false;

        for (uint32_t i = 0; i < entries.size(); i += 1)
        {
            if (!entries[i].valid)
            {
                chosen = i;
                found_empty = true;
                break;
            }
        }

        if (!found_empty)
        {
            for (uint32_t i = 1; i < entries.size(); i += 1)
            {
                if (eviction == EVICT_FIFO)
                {
                    if (entries[i].inserted < entries[chosen].inserted)
                    {
                        chosen = i;
                    }
                }
                else if (eviction == EVICT_LFU)
                {
                    if (entries[i].use_count < entries[chosen].use_count)
                    {
                        chosen = i;
                    }
                }
                else
                {
                    if (entries[i].last_used < entries[chosen].last_used)
                    {
                        chosen = i;
                    }
                }
            }
        }

        clock += 1;

        entries[chosen] = entry;
        entries[chosen].inserted = clock;
        entries[chosen].last_used = clock;
        entries[chosen].use_count = 0;
    }
};