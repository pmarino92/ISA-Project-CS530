/**
 * Name: Philip Marino
 * Date: November 13, 2026
 * Synopsis: The coherency bus. Every HART's level 1 cache registers here,
 *           and every access that could matter to another HART goes
 *           through a this file.
 */

#pragma once

#include "cache.cpp"
#include "config.cpp"

#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <vector>

/*
 * With -cC snoop every request is broadcast to every other HART. With
 * -cC dir a directory remembers which HARTs have asked for each line, and
 * a request only goes to those. Either way there is one mutex, and the
 * seam holds it for the whole of an access, so only one transaction is
 * ever in flight.
 */
class CoherencyBus
{
public:
    explicit CoherencyBus(CoherencyProtocol protocol)
        : mode(protocol),
          caches(),
          directory(),
          serialize()
    {
    }

    // each HART's level 1 cache signs up so the bus can reach it. the
    // HART's private level 2 is reached through it
    void attach(Cache *cache)
    {
        caches.push_back(cache);
    }

    bool enabled() const
    {
        return mode != COHERENCY_NONE;
    }

    bool uses_directory() const
    {
        return mode == COHERENCY_DIRECTORY;
    }

    uint32_t attached_count() const
    {
        return static_cast<uint32_t>(caches.size());
    }

    // the one serialization point every coherent access takes
    std::mutex &serialization_point()
    {
        return serialize;
    }

    /*
     * Before a cache reads a line it does not have. Anyone holding it has
     * to stop claiming an exclusive copy, and a modified copy has to go
     * back down so the reader sees the newer bytes.
     *
     * Reports whether anybody else had it, which decides whether the
     * reader ends up shared or exclusive.
     */
    bool read_request(Cache *requester, uint32_t address)
    {
        if (!enabled())
        {
            return false;
        }

        std::vector<uint32_t> targets = targets_for(requester, address);
        bool found_elsewhere = false;

        for (uint32_t i = 0; i < targets.size(); i += 1)
        {
            Cache *other = caches[targets[i]];

            if (other == requester || !other->holds(address))
            {
                continue;
            }

            found_elsewhere = true;
            other->snoop_downgrade(address);
        }

        if (uses_directory())
        {
            directory[line_of(requester, address)].insert(index_of(requester));
        }

        return found_elsewhere;
    }

    /*
     * Before a cache writes a line. Every other copy is out of date the
     * moment the write lands, so they all go away first.
     */
    void write_request(Cache *requester, uint32_t address)
    {
        if (!enabled())
        {
            return;
        }

        std::vector<uint32_t> targets = targets_for(requester, address);

        for (uint32_t i = 0; i < targets.size(); i += 1)
        {
            Cache *other = caches[targets[i]];

            if (other == requester)
            {
                continue;
            }

            other->snoop_invalidate(address);
        }

        // the writer is now the only one holding the line
        if (uses_directory())
        {
            std::set<uint32_t> &sharers = directory[line_of(requester, address)];
            sharers.clear();
            sharers.insert(index_of(requester));
        }
    }

    // true when any cache other than this one holds the line
    bool shared_by_another(Cache *requester, uint32_t address) const
    {
        for (uint32_t i = 0; i < caches.size(); i += 1)
        {
            if (caches[i] == requester)
            {
                continue;
            }

            if (caches[i]->holds(address))
            {
                return true;
            }
        }

        return false;
    }

    // which HARTs the directory lists for a line, for the tests
    uint32_t directory_sharers(Cache *requester, uint32_t address) const
    {
        std::map<uint32_t, std::set<uint32_t>>::const_iterator entry =
            directory.find(line_of(requester, address));

        if (entry == directory.end())
        {
            return 0;
        }

        return static_cast<uint32_t>(entry->second.size());
    }

private:
    CoherencyProtocol mode;

    // the level 1 caches, one per HART. level 2 sits behind each, and the
    // shared level 3 behind all of them
    std::vector<Cache *> caches;

    // line number to the HARTs that may hold it. an entry is never
    // trimmed when a cache evicts quietly, so it can list a HART that no
    // longer has the line, which only costs a snoop that finds nothing.
    // it never misses one that does
    std::map<uint32_t, std::set<uint32_t>> directory;

    std::mutex serialize;

    // a directory line covers the widest private block, so one entry
    // covers everything a snoop at that address could touch
    static uint32_t line_of(const Cache *requester, uint32_t address)
    {
        return address / requester->private_span();
    }

    uint32_t index_of(const Cache *cache) const
    {
        for (uint32_t i = 0; i < caches.size(); i += 1)
        {
            if (caches[i] == cache)
            {
                return i;
            }
        }

        return 0;
    }

    // a snoop bus asks everyone, a directory only the ones it lists
    std::vector<uint32_t> targets_for(const Cache *requester, uint32_t address) const
    {
        std::vector<uint32_t> targets;

        if (!uses_directory())
        {
            for (uint32_t i = 0; i < caches.size(); i += 1)
            {
                targets.push_back(i);
            }

            return targets;
        }

        std::map<uint32_t, std::set<uint32_t>>::const_iterator entry =
            directory.find(line_of(requester, address));

        if (entry == directory.end())
        {
            return targets;
        }

        std::set<uint32_t>::const_iterator it;
        for (it = entry->second.begin(); it != entry->second.end(); ++it)
        {
            targets.push_back(*it);
        }

        return targets;
    }
};
