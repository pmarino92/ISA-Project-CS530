/**
 * Name: Philip Marino
 * Date: November 13, 2026
 * Synopsis: One level of cache. Holds lines of a configured block size,
 *           grouped into sets by the level's associativity. A lookup that
 *           misses asks the next level down, and the line that comes back
 *           is kept here too. Every line carries a MESI state, so a cache
 *           that shares memory with others knows whether it holds the
 *           only copy and whether that copy has been written to.
 */

#pragma once

#include "config.cpp"
#include "ram.cpp"

#include <cstdint>
#include <vector>

// how long an access takes at each level. these are made up, since the
// writeup does not give numbers, but a hit closer to the HART is faster
const uint32_t LATENCY_L1 = 1;
const uint32_t LATENCY_L2 = 4;
const uint32_t LATENCY_L3 = 10;
const uint32_t LATENCY_MEMORY = 30;

// the four states a line can be in
enum LineState
{
    LINE_INVALID,
    LINE_SHARED,
    LINE_EXCLUSIVE,
    LINE_MODIFIED
};

// one line's worth of data and the bookkeeping that goes with it
struct CacheLine
{
    LineState state;
    uint32_t tag;
    uint32_t address;
    uint64_t inserted;
    uint64_t last_used;
    uint64_t use_count;
    std::vector<uint8_t> bytes;

    CacheLine()
        : state(LINE_INVALID),
          tag(0),
          address(0),
          inserted(0),
          last_used(0),
          use_count(0),
          bytes()
    {
    }

    bool valid() const
    {
        return state != LINE_INVALID;
    }

    // only a modified line has anything memory does not already have
    bool dirty() const
    {
        return state == LINE_MODIFIED;
    }
};

class Cache
{
public:
    // the next level down, which a miss falls through to. the lowest
    // level has none and goes straight to memory
    Cache(const CacheConfig &settings, RAM &memory, Cache *lower, uint32_t hit_cycles)
        : config(settings),
          mem(memory),
          next_level(lower),
          hit_latency(hit_cycles),
          block_bytes(1u << settings.block_exponent),
          ways(ways_for(settings)),
          sets(0),
          lines(),
          clock(0),
          shared_level(false)
    {
        uint32_t lines_total = static_cast<uint32_t>(settings.size) / block_bytes;

        if (lines_total < ways)
        {
            ways = lines_total;
        }

        if (ways == 0)
        {
            ways = 1;
        }

        sets = lines_total / ways;

        if (sets == 0)
        {
            sets = 1;
        }

        lines.resize(sets * ways);

        for (uint32_t i = 0; i < lines.size(); i += 1)
        {
            lines[i].bytes.resize(block_bytes);
        }
    }

    uint32_t set_count() const
    {
        return sets;
    }

    uint32_t way_count() const
    {
        return ways;
    }

    uint32_t block_size() const
    {
        return block_bytes;
    }

    // reads some bytes, pulling the line in from below if it is not here.
    // latency comes back as the number of cycles the access took. bytes
    // are assembled little endian, lowest address in the lowest byte
    bool read(uint32_t address, uint32_t width, uint32_t &value, uint32_t &latency)
    {
        uint8_t buffer[4] = {0, 0, 0, 0};

        if (width > 4 || !read_bytes(address, width, buffer, latency))
        {
            return false;
        }

        uint32_t result = 0;
        for (uint32_t i = 0; i < width; i += 1)
        {
            result = result | (static_cast<uint32_t>(buffer[i]) << (i * 8));
        }

        value = result;
        return true;
    }

    // writes some bytes, pulling the line in first if it is not here
    bool write(uint32_t address, uint32_t width, uint32_t value, uint32_t &latency)
    {
        uint8_t buffer[4] = {0, 0, 0, 0};

        if (width > 4)
        {
            return false;
        }

        for (uint32_t i = 0; i < width; i += 1)
        {
            buffer[i] = static_cast<uint8_t>((value >> (i * 8)) & 0xFF);
        }

        return write_bytes(address, width, buffer, latency);
    }

    /*
     * Reads a run of bytes. Each line the run touches is looked up once
     * and counted as one use, so a level below only sees one access when
     * a level above fills a whole line from it. A run that crosses into
     * the next line is split rather than sent around the cache.
     */
    bool read_bytes(uint32_t address, uint32_t count, uint8_t *out, uint32_t &latency)
    {
        latency = hit_latency;

        uint32_t done = 0;

        while (done < count)
        {
            uint32_t at = address + done;
            uint32_t offset = at & (block_bytes - 1);
            uint32_t chunk = chunk_size(offset, count - done);

            CacheLine *line = find_or_fill(at, latency, false);

            if (line == 0)
            {
                return false;
            }

            touch(*line);

            for (uint32_t i = 0; i < chunk; i += 1)
            {
                out[done + i] = line->bytes[offset + i];
            }

            done += chunk;
        }

        return true;
    }

    // writes a run of bytes, the same way read_bytes reads them
    bool write_bytes(uint32_t address, uint32_t count, const uint8_t *in, uint32_t &latency)
    {
        latency = hit_latency;

        uint32_t done = 0;

        while (done < count)
        {
            uint32_t at = address + done;
            uint32_t offset = at & (block_bytes - 1);
            uint32_t chunk = chunk_size(offset, count - done);

            CacheLine *line = find_or_fill(at, latency, true);

            if (line == 0)
            {
                return false;
            }

            touch(*line);

            for (uint32_t i = 0; i < chunk; i += 1)
            {
                line->bytes[offset + i] = in[done + i];
            }

            // write through sends every store down right away, while write
            // back marks the line and waits for it to be evicted
            if (config.write_policy == WRITE_THROUGH)
            {
                // the level below has the same bytes now, so this line is
                // clean. the bus already took every other copy away, so it
                // is the only one, which is exclusive rather than modified
                line->state = LINE_EXCLUSIVE;

                uint32_t below_latency = 0;

                if (!write_below(at, chunk, in + done, below_latency))
                {
                    return false;
                }

                latency += below_latency;
            }
            else
            {
                line->state = LINE_MODIFIED;
            }

            done += chunk;
        }

        return true;
    }

    // true when the address is already here, without pulling anything in
    bool contains(uint32_t address) const
    {
        return find(address) != 0;
    }

    // what state this cache holds an address in, which is what a snoop
    // asks
    LineState state_of(uint32_t address) const
    {
        const CacheLine *line = find(address);

        if (line == 0)
        {
            return LINE_INVALID;
        }

        return line->state;
    }

    // true when this level or a private level below it holds the address.
    // the shared level is left out, since every HART reaches it anyway
    bool holds(uint32_t address) const
    {
        if (find(address) != 0)
        {
            return true;
        }

        if (private_below())
        {
            return next_level->holds(address);
        }

        return false;
    }

    /*
     * Another cache wants to read this line, so this one can no longer
     * claim to be the only copy. A modified line is written back first,
     * since the reader has to see the newer bytes. The private levels
     * below get the same treatment, top down, so a modified line written
     * back into level 2 is then pushed past it to where the reader can
     * see it.
     */
    void snoop_downgrade(uint32_t address)
    {
        CacheLine *line = find(address);

        if (line != 0)
        {
            if (line->state == LINE_MODIFIED)
            {
                uint32_t latency = 0;
                flush(*line, latency);
            }

            line->state = LINE_SHARED;
        }

        if (private_below())
        {
            next_level->snoop_downgrade(address);
        }
    }

    /*
     * Another cache is writing this line, so this copy is out of date and
     * has to go. A modified line is written back first so its bytes are
     * not lost. A private level 2 holding the line goes too, or this HART
     * would find the old bytes there on its next miss.
     */
    void snoop_invalidate(uint32_t address)
    {
        CacheLine *line = find(address);

        if (line != 0)
        {
            if (line->state == LINE_MODIFIED)
            {
                uint32_t latency = 0;
                flush(*line, latency);
            }

            line->state = LINE_INVALID;
        }

        if (private_below())
        {
            next_level->snoop_invalidate(address);
        }
    }

    // the shared level 3 is marked so snoops stop above it
    void mark_shared()
    {
        shared_level = true;
    }

    bool is_shared() const
    {
        return shared_level;
    }

    // the widest block among this level and the private ones below it,
    // which is the most one snoop can affect
    uint32_t private_span() const
    {
        if (private_below())
        {
            uint32_t below = next_level->private_span();
            return (below > block_bytes) ? below : block_bytes;
        }

        return block_bytes;
    }

    // puts a line into a state, used when a fill finds out whether
    // anyone else has the line
    void set_state(uint32_t address, LineState state)
    {
        CacheLine *line = find(address);

        if (line == 0)
        {
            return;
        }

        line->state = state;
    }

private:
    CacheConfig config;
    RAM &mem;
    Cache *next_level;
    uint32_t hit_latency;

    uint32_t block_bytes;
    uint32_t ways;
    uint32_t sets;

    std::vector<CacheLine> lines;

    // a counter that stands in for time, so FIFO and LRU have something
    // to order by
    uint64_t clock;

    // true for the level every HART shares
    bool shared_level;

    bool private_below() const
    {
        return next_level != 0 && !next_level->shared_level;
    }

    // how much of a run fits in the line it starts in
    uint32_t chunk_size(uint32_t offset, uint32_t left) const
    {
        uint32_t room = block_bytes - offset;
        return (left < room) ? left : room;
    }

    // how many lines share a set, from the level's type
    static uint32_t ways_for(const CacheConfig &settings)
    {
        if (settings.type == CACHE_DIRECT_MAPPED)
        {
            return 1;
        }

        if (settings.type == CACHE_FULLY_ASSOCIATIVE)
        {
            // every line in one set
            return static_cast<uint32_t>(settings.size) / (1u << settings.block_exponent);
        }

        return 1u << settings.ways_exponent;
    }

    uint32_t set_of(uint32_t address) const
    {
        return (address / block_bytes) % sets;
    }

    uint32_t tag_of(uint32_t address) const
    {
        return (address / block_bytes) / sets;
    }

    // marks a line as just used, for whichever policy needs it
    void touch(CacheLine &line)
    {
        clock += 1;
        line.last_used = clock;
        line.use_count += 1;
    }

    // the line holding an address, or null when it is not here
    CacheLine *find(uint32_t address)
    {
        uint32_t index = set_of(address);
        uint32_t want = tag_of(address);

        for (uint32_t way = 0; way < ways; way += 1)
        {
            CacheLine &line = lines[index * ways + way];

            if (line.valid() && line.tag == want)
            {
                return &line;
            }
        }

        return 0;
    }

    const CacheLine *find(uint32_t address) const
    {
        uint32_t index = set_of(address);
        uint32_t want = tag_of(address);

        for (uint32_t way = 0; way < ways; way += 1)
        {
            const CacheLine &line = lines[index * ways + way];

            if (line.valid() && line.tag == want)
            {
                return &line;
            }
        }

        return 0;
    }

    // finds the line holding an address, pulling it in from below if it
    // is not already here
    CacheLine *find_or_fill(uint32_t address, uint32_t &latency, bool for_write)
    {
        CacheLine *line = find(address);

        if (line != 0)
        {
            return line;
        }

        return fill(address, latency, for_write);
    }

    // brings a line in from the next level down, evicting whatever is in
    // the way
    CacheLine *fill(uint32_t address, uint32_t &latency, bool for_write)
    {
        uint32_t index = set_of(address);
        CacheLine &victim = choose_victim(index);

        if (!evict(victim, latency))
        {
            return 0;
        }

        uint32_t start = address - (address % block_bytes);

        // the whole line comes in as one access to the level below
        uint32_t below_latency = 0;

        if (!read_below(start, block_bytes, victim.bytes.data(), below_latency))
        {
            return 0;
        }

        latency += below_latency;

        clock += 1;

        // a line pulled in to be written starts modified, and one pulled
        // in to be read starts as the only copy. the bus moves it to
        // shared when somebody else turns out to have it too
        victim.state = for_write ? LINE_MODIFIED : LINE_EXCLUSIVE;
        victim.tag = tag_of(address);
        victim.address = start;
        victim.inserted = clock;
        victim.last_used = clock;
        victim.use_count = 0;

        return &victim;
    }

    // picks which line in a set gets replaced
    CacheLine &choose_victim(uint32_t index)
    {
        // an empty way is always the best choice
        for (uint32_t way = 0; way < ways; way += 1)
        {
            CacheLine &line = lines[index * ways + way];

            if (!line.valid())
            {
                return line;
            }
        }

        uint32_t chosen = 0;

        for (uint32_t way = 1; way < ways; way += 1)
        {
            const CacheLine &line = lines[index * ways + way];
            const CacheLine &best = lines[index * ways + chosen];

            if (config.eviction_policy == EVICT_FIFO)
            {
                if (line.inserted < best.inserted)
                {
                    chosen = way;
                }
            }
            else if (config.eviction_policy == EVICT_LRU)
            {
                if (line.last_used < best.last_used)
                {
                    chosen = way;
                }
            }
            else
            {
                if (line.use_count < best.use_count)
                {
                    chosen = way;
                }
            }
        }

        return lines[index * ways + chosen];
    }

    // writes a dirty line back before its space is reused
    bool evict(CacheLine &line, uint32_t &latency)
    {
        if (!line.valid() || !line.dirty())
        {
            line.state = LINE_INVALID;
            return true;
        }

        if (!flush(line, latency))
        {
            return false;
        }

        line.state = LINE_INVALID;
        return true;
    }

    // pushes a line's bytes down to the next level as one access
    bool flush(CacheLine &line, uint32_t &latency)
    {
        uint32_t below_latency = 0;

        if (!write_below(line.address, block_bytes, line.bytes.data(), below_latency))
        {
            return false;
        }

        latency += below_latency;
        return true;
    }

    // the next level down, or memory when this is the last one
    bool read_below(uint32_t address, uint32_t count, uint8_t *out, uint32_t &latency)
    {
        if (next_level != 0)
        {
            return next_level->read_bytes(address, count, out, latency);
        }

        latency = LATENCY_MEMORY;

        for (uint32_t i = 0; i < count; i += 1)
        {
            uint32_t byte_value = 0;

            if (!mem.read(address + i, 1, byte_value))
            {
                return false;
            }

            out[i] = static_cast<uint8_t>(byte_value);
        }

        return true;
    }

    bool write_below(uint32_t address, uint32_t count, const uint8_t *in, uint32_t &latency)
    {
        if (next_level != 0)
        {
            return next_level->write_bytes(address, count, in, latency);
        }

        latency = LATENCY_MEMORY;

        for (uint32_t i = 0; i < count; i += 1)
        {
            if (!mem.write(address + i, 1, in[i]))
            {
                return false;
            }
        }

        return true;
    }
};
