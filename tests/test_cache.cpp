/**
 * Name: Philip Marino
 * Date: November 13, 2026
 * Synopsis: Unit tests for one cache level. Covers geometry for all three
 *           mappings, hits and misses, filling from the level below, the
 *           three eviction policies, write-through against write-back
 *           with dirty lines flushed on eviction, and the latency an
 *           access reports.
 */

#include "../src/cache.cpp"

#include <cstdint>
#include <iostream>

static uint32_t failures = 0;

static void check(bool condition, const char *label)
{
    if (condition)
    {
        std::cout << "PASS: " << label << "\n";
    }
    else
    {
        std::cout << "FAIL: " << label << "\n";
        failures += 1;
    }
}

// a cache level with the given shape. size and block size are in bytes
static CacheConfig make_config(CacheType type, uint32_t ways_exponent,
                               uint64_t size, uint32_t block_exponent,
                               WritePolicy write_policy,
                               EvictionPolicy eviction_policy)
{
    CacheConfig config;
    config.type = type;
    config.ways_exponent = ways_exponent;
    config.size = size;
    config.block_exponent = block_exponent;
    config.write_policy = write_policy;
    config.eviction_policy = eviction_policy;

    return config;
}

// reads and throws away the latency, which most tests do not care about
static bool read(Cache &cache, uint32_t address, uint32_t width, uint32_t &value)
{
    uint32_t latency = 0;
    return cache.read(address, width, value, latency);
}

static bool write(Cache &cache, uint32_t address, uint32_t width, uint32_t value)
{
    uint32_t latency = 0;
    return cache.write(address, width, value, latency);
}

// fills memory with a pattern so a test can tell which bytes came from
// where
static void seed_memory(RAM &memory, uint32_t count)
{
    for (uint32_t i = 0; i < count; i += 4)
    {
        memory.write(i, 4, i);
    }
}

static void test_direct_mapped_geometry()
{
    RAM memory(4096);
    // 256 bytes of 16 byte lines, one way, so 16 sets
    CacheConfig config = make_config(CACHE_DIRECT_MAPPED, 0, 256, 4,
                                     WRITE_THROUGH, EVICT_FIFO);
    Cache cache(config, memory, 0, LATENCY_L1);

    check(cache.way_count() == 1, "a direct mapped cache has one way");
    check(cache.set_count() == 16, "and one set per line");
    check(cache.block_size() == 16, "with the configured block size");
}

static void test_set_associative_geometry()
{
    RAM memory(4096);
    // 256 bytes of 16 byte lines, four ways, so four sets
    CacheConfig config = make_config(CACHE_SET_ASSOCIATIVE, 2, 256, 4,
                                     WRITE_THROUGH, EVICT_FIFO);
    Cache cache(config, memory, 0, LATENCY_L1);

    check(cache.way_count() == 4, "four ways from an exponent of two");
    check(cache.set_count() == 4, "and the lines split evenly across sets");
}

static void test_fully_associative_geometry()
{
    RAM memory(4096);
    // every line in one set
    CacheConfig config = make_config(CACHE_FULLY_ASSOCIATIVE, 0, 256, 4,
                                     WRITE_THROUGH, EVICT_FIFO);
    Cache cache(config, memory, 0, LATENCY_L1);

    check(cache.set_count() == 1, "a fully associative cache has one set");
    check(cache.way_count() == 16, "holding every line");
}

static void test_a_read_pulls_the_line_in()
{
    RAM memory(4096);
    seed_memory(memory, 256);

    CacheConfig config = make_config(CACHE_DIRECT_MAPPED, 0, 256, 4,
                                     WRITE_THROUGH, EVICT_FIFO);
    Cache cache(config, memory, 0, LATENCY_L1);

    check(!cache.contains(0x40), "the line is not there to start");

    uint32_t value = 0;
    check(read(cache, 0x40, 4, value), "a read works");
    check(value == 0x40, "and gives back what is in memory");
    check(cache.contains(0x40), "and the line is kept");
}

static void test_a_whole_line_comes_in_at_once()
{
    RAM memory(4096);
    seed_memory(memory, 256);

    CacheConfig config = make_config(CACHE_DIRECT_MAPPED, 0, 256, 4,
                                     WRITE_THROUGH, EVICT_FIFO);
    Cache cache(config, memory, 0, LATENCY_L1);

    uint32_t value = 0;
    read(cache, 0x40, 4, value);

    // a 16 byte line starting at 0x40 covers 0x40 through 0x4F, so
    // everything in it should be a hit now
    check(cache.contains(0x44), "a neighbor in the same line is there too");
    check(cache.contains(0x4C), "all the way to the end of the line");
    check(!cache.contains(0x50), "but the next line is not");
}

static void test_reads_within_a_line_are_hits()
{
    RAM memory(4096);
    seed_memory(memory, 256);

    CacheConfig config = make_config(CACHE_DIRECT_MAPPED, 0, 256, 4,
                                     WRITE_THROUGH, EVICT_FIFO);
    Cache cache(config, memory, 0, LATENCY_L1);

    uint32_t value = 0;

    read(cache, 0x40, 4, value);
    check(value == 0x40, "the first word of the line");

    read(cache, 0x44, 4, value);
    check(value == 0x44, "the second");

    read(cache, 0x4C, 4, value);
    check(value == 0x4C, "and the last");
}

static void test_sub_word_reads()
{
    RAM memory(4096);
    memory.write(0x40, 4, 0xAABBCCDD);

    CacheConfig config = make_config(CACHE_DIRECT_MAPPED, 0, 256, 4,
                                     WRITE_THROUGH, EVICT_FIFO);
    Cache cache(config, memory, 0, LATENCY_L1);

    uint32_t value = 0;

    read(cache, 0x40, 1, value);
    check(value == 0xDD, "a byte read");

    read(cache, 0x40, 2, value);
    check(value == 0xCCDD, "a halfword read");

    read(cache, 0x42, 2, value);
    check(value == 0xAABB, "a halfword from further into the word");
}

static void test_a_hit_is_cheaper_than_a_miss()
{
    RAM memory(4096);
    seed_memory(memory, 256);

    CacheConfig config = make_config(CACHE_DIRECT_MAPPED, 0, 256, 4,
                                     WRITE_THROUGH, EVICT_FIFO);
    Cache cache(config, memory, 0, LATENCY_L1);

    uint32_t value = 0;

    uint32_t miss_latency = 0;
    cache.read(0x40, 4, value, miss_latency);

    uint32_t hit_latency = 0;
    cache.read(0x40, 4, value, hit_latency);

    check(hit_latency == LATENCY_L1, "a hit costs just this level");
    check(miss_latency > hit_latency, "and a miss costs more");
}

static void test_a_deeper_hit_costs_more()
{
    RAM memory(4096);
    seed_memory(memory, 2048);

    CacheConfig lower_config = make_config(CACHE_DIRECT_MAPPED, 0, 512, 5,
                                           WRITE_BACK, EVICT_LRU);
    Cache lower(lower_config, memory, 0, LATENCY_L2);

    CacheConfig upper_config = make_config(CACHE_DIRECT_MAPPED, 0, 128, 4,
                                           WRITE_THROUGH, EVICT_LRU);
    Cache upper(upper_config, memory, &lower, LATENCY_L1);

    uint32_t value = 0;

    // the first read misses both levels and goes to memory
    uint32_t cold = 0;
    upper.read(0x40, 4, value, cold);

    // now hit at the top
    uint32_t warm = 0;
    upper.read(0x40, 4, value, warm);

    check(warm == LATENCY_L1, "a hit at the top level is the cheapest");
    check(cold > warm, "and a cold miss costs a lot more");
}

static void test_write_through_reaches_memory()
{
    RAM memory(4096);
    seed_memory(memory, 256);

    CacheConfig config = make_config(CACHE_DIRECT_MAPPED, 0, 256, 4,
                                     WRITE_THROUGH, EVICT_FIFO);
    Cache cache(config, memory, 0, LATENCY_L1);

    write(cache, 0x40, 4, 0xDEADBEEF);

    uint32_t value = 0;
    memory.read(0x40, 4, value);

    check(value == 0xDEADBEEF, "a write through store lands in memory right away");
}

static void test_write_back_waits()
{
    RAM memory(4096);
    seed_memory(memory, 256);

    CacheConfig config = make_config(CACHE_DIRECT_MAPPED, 0, 256, 4,
                                     WRITE_BACK, EVICT_FIFO);
    Cache cache(config, memory, 0, LATENCY_L1);

    write(cache, 0x40, 4, 0xDEADBEEF);

    uint32_t in_memory = 0;
    memory.read(0x40, 4, in_memory);
    check(in_memory == 0x40, "a write back store does not reach memory yet");

    uint32_t in_cache = 0;
    read(cache, 0x40, 4, in_cache);
    check(in_cache == 0xDEADBEEF, "but the cache has the new value");
}

static void test_a_dirty_line_is_flushed_on_eviction()
{
    RAM memory(4096);
    seed_memory(memory, 2048);

    // one set per line, so two addresses 256 bytes apart collide
    CacheConfig config = make_config(CACHE_DIRECT_MAPPED, 0, 256, 4,
                                     WRITE_BACK, EVICT_FIFO);
    Cache cache(config, memory, 0, LATENCY_L1);

    write(cache, 0x40, 4, 0xDEADBEEF);

    // pull in a line that maps to the same set, pushing the dirty one out
    uint32_t value = 0;
    read(cache, 0x140, 4, value);

    uint32_t in_memory = 0;
    memory.read(0x40, 4, in_memory);

    check(in_memory == 0xDEADBEEF, "the dirty line is written back when evicted");
}

static void test_a_clean_line_is_not_written_back()
{
    RAM memory(4096);
    seed_memory(memory, 2048);

    CacheConfig config = make_config(CACHE_DIRECT_MAPPED, 0, 256, 4,
                                     WRITE_BACK, EVICT_FIFO);
    Cache cache(config, memory, 0, LATENCY_L1);

    uint32_t value = 0;
    read(cache, 0x40, 4, value);

    // change memory behind the cache's back, then evict the clean line.
    // a line that was only read should not overwrite what is there
    memory.write(0x40, 4, 0x99999999);
    read(cache, 0x140, 4, value);

    uint32_t in_memory = 0;
    memory.read(0x40, 4, in_memory);

    check(in_memory == 0x99999999, "a clean line leaves memory alone on eviction");
}

static void test_a_write_miss_pulls_the_line_in()
{
    RAM memory(4096);
    seed_memory(memory, 256);

    CacheConfig config = make_config(CACHE_DIRECT_MAPPED, 0, 256, 4,
                                     WRITE_BACK, EVICT_FIFO);
    Cache cache(config, memory, 0, LATENCY_L1);

    // write one word of a line that is not here yet
    write(cache, 0x40, 4, 0xDEADBEEF);

    // the rest of the line should have come in from memory, not be zeros
    uint32_t neighbor = 0;
    read(cache, 0x44, 4, neighbor);

    check(neighbor == 0x44, "a write miss brings the whole line in first");
}

static void test_fifo_eviction()
{
    RAM memory(4096);
    seed_memory(memory, 2048);

    // two ways in one set, so the third fill evicts something
    CacheConfig config = make_config(CACHE_SET_ASSOCIATIVE, 1, 32, 4,
                                     WRITE_THROUGH, EVICT_FIFO);
    Cache cache(config, memory, 0, LATENCY_L1);

    uint32_t value = 0;

    read(cache, 0x00, 4, value); // first in
    read(cache, 0x20, 4, value); // second in

    // use the first one again. FIFO does not care about that
    read(cache, 0x00, 4, value);

    read(cache, 0x40, 4, value); // something has to go

    check(!cache.contains(0x00), "FIFO throws out whatever came in first");
    check(cache.contains(0x20), "and keeps the newer line");
}

static void test_lru_eviction()
{
    RAM memory(4096);
    seed_memory(memory, 2048);

    CacheConfig config = make_config(CACHE_SET_ASSOCIATIVE, 1, 32, 4,
                                     WRITE_THROUGH, EVICT_LRU);
    Cache cache(config, memory, 0, LATENCY_L1);

    uint32_t value = 0;

    read(cache, 0x00, 4, value);
    read(cache, 0x20, 4, value);

    // touching the older line makes the other one the stale one
    read(cache, 0x00, 4, value);

    read(cache, 0x40, 4, value);

    check(cache.contains(0x00), "LRU keeps the line that was used most recently");
    check(!cache.contains(0x20), "and throws out the one nobody touched");
}

static void test_lfu_eviction()
{
    RAM memory(4096);
    seed_memory(memory, 2048);

    CacheConfig config = make_config(CACHE_SET_ASSOCIATIVE, 1, 32, 4,
                                     WRITE_THROUGH, EVICT_LFU);
    Cache cache(config, memory, 0, LATENCY_L1);

    uint32_t value = 0;

    read(cache, 0x00, 4, value);
    read(cache, 0x20, 4, value);

    // use one line several times
    read(cache, 0x00, 4, value);
    read(cache, 0x00, 4, value);
    read(cache, 0x00, 4, value);

    read(cache, 0x40, 4, value);

    check(cache.contains(0x00), "LFU keeps the line used most often");
    check(!cache.contains(0x20), "and throws out the one used least");
}

static void test_empty_ways_are_used_first()
{
    RAM memory(4096);
    seed_memory(memory, 2048);

    CacheConfig config = make_config(CACHE_SET_ASSOCIATIVE, 2, 64, 4,
                                     WRITE_THROUGH, EVICT_LRU);
    Cache cache(config, memory, 0, LATENCY_L1);

    uint32_t value = 0;

    // four ways in one set, so four lines fit without anything leaving
    read(cache, 0x00, 4, value);
    read(cache, 0x40, 4, value);
    read(cache, 0x80, 4, value);
    read(cache, 0xC0, 4, value);

    check(cache.contains(0x00), "the first line is still there");
    check(cache.contains(0x40), "and the second");
    check(cache.contains(0x80), "and the third");
    check(cache.contains(0xC0), "and the fourth");
}

static void test_a_set_associative_cache_holds_colliding_lines()
{
    RAM memory(4096);
    seed_memory(memory, 2048);

    // four sets of four ways. 0x00 and 0x40 land in the same set
    CacheConfig config = make_config(CACHE_SET_ASSOCIATIVE, 2, 256, 4,
                                     WRITE_THROUGH, EVICT_LRU);
    Cache cache(config, memory, 0, LATENCY_L1);

    uint32_t value = 0;

    read(cache, 0x00, 4, value);
    read(cache, 0x40, 4, value);

    check(cache.contains(0x00), "two lines that collide both fit");
    check(cache.contains(0x40), "since the set has room for both");
}

static void test_a_direct_mapped_cache_cannot()
{
    RAM memory(4096);
    seed_memory(memory, 2048);

    // 16 sets of one way. 0x00 and 0x100 land in the same one
    CacheConfig config = make_config(CACHE_DIRECT_MAPPED, 0, 256, 4,
                                     WRITE_THROUGH, EVICT_LRU);
    Cache cache(config, memory, 0, LATENCY_L1);

    uint32_t value = 0;

    read(cache, 0x00, 4, value);
    read(cache, 0x100, 4, value);

    check(!cache.contains(0x00), "with one way the first line has to go");
    check(cache.contains(0x100), "and the second takes its place");
}

static void test_a_miss_falls_through_to_the_level_below()
{
    RAM memory(4096);
    seed_memory(memory, 2048);

    CacheConfig lower_config = make_config(CACHE_DIRECT_MAPPED, 0, 512, 5,
                                           WRITE_BACK, EVICT_LRU);
    Cache lower(lower_config, memory, 0, LATENCY_L2);

    CacheConfig upper_config = make_config(CACHE_DIRECT_MAPPED, 0, 128, 4,
                                           WRITE_THROUGH, EVICT_LRU);
    Cache upper(upper_config, memory, &lower, LATENCY_L1);

    uint32_t value = 0;
    check(read(upper, 0x40, 4, value), "a read through two levels works");
    check(value == 0x40, "and gives back the right value");
}

static void test_a_lower_level_hit_fills_the_higher_one()
{
    RAM memory(4096);
    seed_memory(memory, 2048);

    CacheConfig lower_config = make_config(CACHE_DIRECT_MAPPED, 0, 512, 5,
                                           WRITE_BACK, EVICT_LRU);
    Cache lower(lower_config, memory, 0, LATENCY_L2);

    CacheConfig upper_config = make_config(CACHE_DIRECT_MAPPED, 0, 128, 4,
                                           WRITE_THROUGH, EVICT_LRU);
    Cache upper(upper_config, memory, &lower, LATENCY_L1);

    uint32_t value = 0;
    read(upper, 0x40, 4, value);

    check(upper.contains(0x40), "the line is kept at the upper level");
    check(lower.contains(0x40), "and at the lower one it came through");
}

static void test_a_write_through_store_reaches_every_level()
{
    RAM memory(4096);
    seed_memory(memory, 2048);

    CacheConfig lower_config = make_config(CACHE_DIRECT_MAPPED, 0, 512, 5,
                                           WRITE_THROUGH, EVICT_LRU);
    Cache lower(lower_config, memory, 0, LATENCY_L2);

    CacheConfig upper_config = make_config(CACHE_DIRECT_MAPPED, 0, 128, 4,
                                           WRITE_THROUGH, EVICT_LRU);
    Cache upper(upper_config, memory, &lower, LATENCY_L1);

    write(upper, 0x40, 4, 0xDEADBEEF);

    uint32_t in_memory = 0;
    memory.read(0x40, 4, in_memory);

    check(in_memory == 0xDEADBEEF, "a store goes all the way down when every level writes through");
}

static void test_a_write_back_level_stops_the_store()
{
    RAM memory(4096);
    seed_memory(memory, 2048);

    // the lower level holds onto the write instead of passing it on
    CacheConfig lower_config = make_config(CACHE_DIRECT_MAPPED, 0, 512, 5,
                                           WRITE_BACK, EVICT_LRU);
    Cache lower(lower_config, memory, 0, LATENCY_L2);

    CacheConfig upper_config = make_config(CACHE_DIRECT_MAPPED, 0, 128, 4,
                                           WRITE_THROUGH, EVICT_LRU);
    Cache upper(upper_config, memory, &lower, LATENCY_L1);

    write(upper, 0x40, 4, 0xDEADBEEF);

    uint32_t in_memory = 0;
    memory.read(0x40, 4, in_memory);
    check(in_memory == 0x40, "memory has not seen the store yet");

    uint32_t through_cache = 0;
    read(upper, 0x40, 4, through_cache);
    check(through_cache == 0xDEADBEEF, "but reading it back gives the new value");
}

static void test_an_out_of_bounds_access_fails()
{
    RAM memory(256);

    CacheConfig config = make_config(CACHE_DIRECT_MAPPED, 0, 256, 4,
                                     WRITE_THROUGH, EVICT_FIFO);
    Cache cache(config, memory, 0, LATENCY_L1);

    uint32_t value = 0;
    check(!read(cache, 0x1000, 4, value), "a read past the end of memory fails");
    check(!write(cache, 0x1000, 4, 0xFF), "and so does a write");
}

static void test_an_access_across_two_lines_stays_in_the_cache()
{
    RAM memory(4096);
    seed_memory(memory, 4096);

    // four byte lines, so a word at an odd address spans two of them
    CacheConfig config = make_config(CACHE_DIRECT_MAPPED, 0, 64, 2,
                                     WRITE_BACK, EVICT_LRU);
    Cache cache(config, memory, 0, LATENCY_L1);

    check(write(cache, 0x102, 4, 0xAABBCCDD), "a word across two lines is written");

    uint32_t value = 0;
    check(read(cache, 0x102, 4, value) && value == 0xAABBCCDD,
          "and reads back from the cache");

    uint32_t in_memory = 0;
    memory.read(0x102, 4, in_memory);
    check(in_memory != 0xAABBCCDD, "without going around a write back cache");
}

static void test_a_fill_is_one_use_below()
{
    RAM memory(4096);

    // level 2 is LFU, two ways, one set. a fill into level 1 should
    // count as one use of the level 2 line, not one per byte
    CacheConfig lower_config = make_config(CACHE_FULLY_ASSOCIATIVE, 0, 32, 4,
                                           WRITE_BACK, EVICT_LFU);
    Cache lower(lower_config, memory, 0, LATENCY_L2);

    CacheConfig upper_config = make_config(CACHE_DIRECT_MAPPED, 0, 16, 4,
                                           WRITE_BACK, EVICT_LRU);
    Cache upper(upper_config, memory, &lower, LATENCY_L1);

    uint32_t value = 0;

    // line A is filled once through level 1. line B is read at level 2
    // directly three times
    read(upper, 0x00, 4, value);
    read(lower, 0x10, 4, value);
    read(lower, 0x10, 4, value);
    read(lower, 0x10, 4, value);

    // a third line forces level 2 to evict. A was used once, B three
    // times, so A goes
    read(lower, 0x20, 4, value);

    check(lower.contains(0x10), "level 2 keeps the line it used more");
    check(!lower.contains(0x00), "and evicts the one a single fill touched");
}

int main()
{
    test_direct_mapped_geometry();
    test_set_associative_geometry();
    test_fully_associative_geometry();

    test_a_read_pulls_the_line_in();
    test_a_whole_line_comes_in_at_once();
    test_reads_within_a_line_are_hits();
    test_sub_word_reads();

    test_a_hit_is_cheaper_than_a_miss();
    test_a_deeper_hit_costs_more();

    test_write_through_reaches_memory();
    test_write_back_waits();
    test_a_dirty_line_is_flushed_on_eviction();
    test_a_clean_line_is_not_written_back();
    test_a_write_miss_pulls_the_line_in();

    test_fifo_eviction();
    test_lru_eviction();
    test_lfu_eviction();
    test_empty_ways_are_used_first();

    test_a_set_associative_cache_holds_colliding_lines();
    test_a_direct_mapped_cache_cannot();

    test_a_miss_falls_through_to_the_level_below();
    test_a_lower_level_hit_fills_the_higher_one();
    test_a_write_through_store_reaches_every_level();
    test_a_write_back_level_stops_the_store();

    test_an_out_of_bounds_access_fails();
    test_an_access_across_two_lines_stays_in_the_cache();
    test_a_fill_is_one_use_below();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}