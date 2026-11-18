/**
 * Name: Philip Marino
 * Date: November 13, 2026
 * Synopsis: Unit tests for the MMU and TLB. Covers the bypass paths, the
 *           two level walk, megapages, every page fault cause, the
 *           permission checks, TLB hits and LRU eviction, flushing, and
 *           the latency a walk costs.
 */

#include "../src/mmu.cpp"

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

// where the test page tables live in memory
static const uint32_t ROOT_TABLE = 0x1000;
static const uint32_t LEAF_TABLE = 0x2000;

// builds a page table entry out of a physical page number and some flags
static uint32_t make_pte(uint32_t ppn, uint32_t flags)
{
    return (ppn << 10) | flags;
}

// points satp at a root table and turns translation on
static void enable_translation(CSRFile &csrs, uint32_t table_address)
{
    uint32_t satp = SATP_MODE_BIT | (table_address >> PAGE_SHIFT);
    csrs.write(CSR_SATP, satp);
}

// memory starts uninitialized, so a table has to be cleared before an
// entry can be counted on to be invalid
static void clear_table(RAM &memory, uint32_t table_address)
{
    for (uint32_t i = 0; i < 4096; i += 4)
    {
        memory.write(table_address + i, 4, 0);
    }
}

// sets up a two level mapping from one virtual page to one physical page
static void map_page(RAM &memory, uint32_t virtual_address,
                     uint32_t physical_address, uint32_t flags)
{
    uint32_t vpn1 = (virtual_address >> MEGAPAGE_SHIFT) & 0x3FF;
    uint32_t vpn0 = (virtual_address >> PAGE_SHIFT) & 0x3FF;

    // the root entry points at the leaf table and is not a leaf itself
    memory.write(ROOT_TABLE + vpn1 * 4, 4, make_pte(LEAF_TABLE >> PAGE_SHIFT, PTE_VALID));

    // the leaf entry carries the physical page and the permissions
    memory.write(LEAF_TABLE + vpn0 * 4, 4,
                 make_pte(physical_address >> PAGE_SHIFT, PTE_VALID | flags));
}

// runs a translation and throws away the latency, which most tests do
// not care about
static TranslationResult translate(MMU &mmu, uint32_t address,
                                   AccessKind kind, uint32_t &physical)
{
    uint32_t latency = 0;
    return mmu.translate(address, kind, physical, latency);
}

static void test_the_mmu_off_leaves_addresses_alone()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, false);

    MMU mmu(memory, 0, csrs, false, 8, EVICT_LRU);

    uint32_t physical = 0;
    check(translate(mmu, 0x4000, ACCESS_LOAD, physical) == TRANSLATE_OK,
          "a translation with the MMU off works");
    check(physical == 0x4000, "and gives back the same address");
}

static void test_satp_cleared_leaves_addresses_alone()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    // satp starts at zero, which is bare mode
    MMU mmu(memory, 0, csrs, true, 8, EVICT_LRU);

    uint32_t physical = 0;
    check(translate(mmu, 0x4000, ACCESS_LOAD, physical) == TRANSLATE_OK,
          "a translation with satp cleared works");
    check(physical == 0x4000, "and gives back the same address");
}

static void test_a_bypassed_address_is_still_bounds_checked()
{
    RAM memory(4096);
    CSRFile csrs(0, false);

    MMU mmu(memory, 0, csrs, false, 8, EVICT_LRU);

    uint32_t physical = 0;
    check(translate(mmu, 0x8000, ACCESS_LOAD, physical) == TRANSLATE_ACCESS_FAULT,
          "an address past the end of memory is an access fault");
}

static void test_a_two_level_walk()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    map_page(memory, 0x8000, 0x5000, PTE_READ | PTE_WRITE);
    enable_translation(csrs, ROOT_TABLE);

    MMU mmu(memory, 0, csrs, true, 8, EVICT_LRU);

    uint32_t physical = 0;
    check(translate(mmu, 0x8000, ACCESS_LOAD, physical) == TRANSLATE_OK,
          "a mapped page translates");
    check(physical == 0x5000, "to the physical page it was mapped to");
}

static void test_the_offset_is_carried_through()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    map_page(memory, 0x8000, 0x5000, PTE_READ);
    enable_translation(csrs, ROOT_TABLE);

    MMU mmu(memory, 0, csrs, true, 8, EVICT_LRU);

    uint32_t physical = 0;
    translate(mmu, 0x8ABC, ACCESS_LOAD, physical);

    check(physical == 0x5ABC, "the low twelve bits come through untouched");
}

static void test_different_pages_map_differently()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    map_page(memory, 0x8000, 0x5000, PTE_READ);
    map_page(memory, 0x9000, 0x7000, PTE_READ);
    enable_translation(csrs, ROOT_TABLE);

    MMU mmu(memory, 0, csrs, true, 8, EVICT_LRU);

    uint32_t first = 0;
    uint32_t second = 0;

    translate(mmu, 0x8000, ACCESS_LOAD, first);
    translate(mmu, 0x9000, ACCESS_LOAD, second);

    check(first == 0x5000, "the first page goes where it was mapped");
    check(second == 0x7000, "and the second somewhere else");
}

static void test_an_invalid_entry_is_a_page_fault()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    clear_table(memory, ROOT_TABLE);
    enable_translation(csrs, ROOT_TABLE);

    MMU mmu(memory, 0, csrs, true, 8, EVICT_LRU);

    uint32_t physical = 0;
    check(translate(mmu, 0x8000, ACCESS_LOAD, physical) == TRANSLATE_PAGE_FAULT,
          "an unmapped address is a page fault");
}

static void test_an_invalid_leaf_is_a_page_fault()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    clear_table(memory, LEAF_TABLE);

    uint32_t vpn1 = (0x8000 >> MEGAPAGE_SHIFT) & 0x3FF;

    // the root points at a leaf table, but the entry there is not valid
    memory.write(ROOT_TABLE + vpn1 * 4, 4,
                 make_pte(LEAF_TABLE >> PAGE_SHIFT, PTE_VALID));

    enable_translation(csrs, ROOT_TABLE);

    MMU mmu(memory, 0, csrs, true, 8, EVICT_LRU);

    uint32_t physical = 0;
    check(translate(mmu, 0x8000, ACCESS_LOAD, physical) == TRANSLATE_PAGE_FAULT,
          "an invalid second level entry is a page fault");
}

static void test_no_leaf_by_the_last_level_is_a_page_fault()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    uint32_t vpn1 = (0x8000 >> MEGAPAGE_SHIFT) & 0x3FF;
    uint32_t vpn0 = (0x8000 >> PAGE_SHIFT) & 0x3FF;

    memory.write(ROOT_TABLE + vpn1 * 4, 4,
                 make_pte(LEAF_TABLE >> PAGE_SHIFT, PTE_VALID));

    // a valid entry with no permission bits is a pointer, and there is
    // nothing below this level for it to point at
    memory.write(LEAF_TABLE + vpn0 * 4, 4, make_pte(0x9, PTE_VALID));

    enable_translation(csrs, ROOT_TABLE);

    MMU mmu(memory, 0, csrs, true, 8, EVICT_LRU);

    uint32_t physical = 0;
    check(translate(mmu, 0x8000, ACCESS_LOAD, physical) == TRANSLATE_PAGE_FAULT,
          "a pointer at the last level is a page fault");
}

static void test_permission_bits_are_checked()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    // readable but not writable or executable
    map_page(memory, 0x8000, 0x5000, PTE_READ);
    enable_translation(csrs, ROOT_TABLE);

    MMU mmu(memory, 0, csrs, true, 0, EVICT_LRU);

    uint32_t physical = 0;

    check(translate(mmu, 0x8000, ACCESS_LOAD, physical) == TRANSLATE_OK,
          "a load works on a readable page");

    check(translate(mmu, 0x8000, ACCESS_STORE, physical) == TRANSLATE_PAGE_FAULT,
          "a store does not");

    check(translate(mmu, 0x8000, ACCESS_FETCH, physical) == TRANSLATE_PAGE_FAULT,
          "and neither does a fetch");
}

static void test_a_writable_page_allows_stores()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    map_page(memory, 0x8000, 0x5000, PTE_READ | PTE_WRITE);
    enable_translation(csrs, ROOT_TABLE);

    MMU mmu(memory, 0, csrs, true, 0, EVICT_LRU);

    uint32_t physical = 0;
    check(translate(mmu, 0x8000, ACCESS_STORE, physical) == TRANSLATE_OK,
          "a store works on a writable page");
}

static void test_an_executable_page_allows_fetches()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    map_page(memory, 0x8000, 0x5000, PTE_READ | PTE_EXECUTE);
    enable_translation(csrs, ROOT_TABLE);

    MMU mmu(memory, 0, csrs, true, 0, EVICT_LRU);

    uint32_t physical = 0;
    check(translate(mmu, 0x8000, ACCESS_FETCH, physical) == TRANSLATE_OK,
          "a fetch works on an executable page");
}

static void test_a_megapage_stops_at_the_first_level()
{
    RAM memory(1 << 24);
    CSRFile csrs(0, true);

    uint32_t vpn1 = (0x800000 >> MEGAPAGE_SHIFT) & 0x3FF;

    // a leaf at the first level, mapping four mebibytes at once
    uint32_t ppn = (0x400000 >> PAGE_SHIFT);
    memory.write(ROOT_TABLE + vpn1 * 4, 4, make_pte(ppn, PTE_VALID | PTE_READ));

    enable_translation(csrs, ROOT_TABLE);

    MMU mmu(memory, 0, csrs, true, 8, EVICT_LRU);

    uint32_t physical = 0;
    check(translate(mmu, 0x800000, ACCESS_LOAD, physical) == TRANSLATE_OK,
          "a megapage translates without a second level");
    check(physical == 0x400000, "to the start of its four mebibyte page");
}

static void test_a_megapage_carries_its_whole_offset()
{
    RAM memory(1 << 24);
    CSRFile csrs(0, true);

    uint32_t vpn1 = (0x800000 >> MEGAPAGE_SHIFT) & 0x3FF;
    uint32_t ppn = (0x400000 >> PAGE_SHIFT);
    memory.write(ROOT_TABLE + vpn1 * 4, 4, make_pte(ppn, PTE_VALID | PTE_READ));

    enable_translation(csrs, ROOT_TABLE);

    MMU mmu(memory, 0, csrs, true, 8, EVICT_LRU);

    // a megapage offset is twenty two bits, not twelve
    uint32_t physical = 0;
    translate(mmu, 0x812345, ACCESS_LOAD, physical);

    check(physical == 0x412345, "the whole offset comes through");
}

static void test_a_tlb_hit_does_not_need_the_tables()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    map_page(memory, 0x8000, 0x5000, PTE_READ);
    enable_translation(csrs, ROOT_TABLE);

    MMU mmu(memory, 0, csrs, true, 8, EVICT_LRU);

    uint32_t physical = 0;
    translate(mmu, 0x8000, ACCESS_LOAD, physical);

    // wipe the tables. a second translation can only work if it was
    // remembered
    uint32_t vpn1 = (0x8000 >> MEGAPAGE_SHIFT) & 0x3FF;
    memory.write(ROOT_TABLE + vpn1 * 4, 4, 0);

    uint32_t again = 0;
    check(translate(mmu, 0x8000, ACCESS_LOAD, again) == TRANSLATE_OK,
          "the second translation comes from the TLB");
    check(again == 0x5000, "and gives the same answer");
}

static void test_a_tlb_hit_costs_nothing()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    map_page(memory, 0x8000, 0x5000, PTE_READ);
    enable_translation(csrs, ROOT_TABLE);

    MMU mmu(memory, 0, csrs, true, 8, EVICT_LRU);

    uint32_t physical = 0;

    uint32_t first_latency = 0;
    mmu.translate(0x8000, ACCESS_LOAD, physical, first_latency);

    uint32_t second_latency = 0;
    mmu.translate(0x8000, ACCESS_LOAD, physical, second_latency);

    check(first_latency > 0, "a walk costs time");
    check(second_latency == 0, "and a remembered translation does not");
}

static void test_a_bypassed_translation_costs_nothing()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, false);

    MMU mmu(memory, 0, csrs, false, 8, EVICT_LRU);

    uint32_t physical = 0;
    uint32_t latency = 0;
    mmu.translate(0x4000, ACCESS_LOAD, physical, latency);

    check(latency == 0, "there is nothing to walk with the MMU off");
}

static void test_the_tlb_can_be_turned_off()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    map_page(memory, 0x8000, 0x5000, PTE_READ);
    enable_translation(csrs, ROOT_TABLE);

    MMU mmu(memory, 0, csrs, true, 0, EVICT_LRU);

    check(!mmu.tlb_enabled(), "a TLB with no slots is off");

    uint32_t physical = 0;
    translate(mmu, 0x8000, ACCESS_LOAD, physical);

    // wipe the tables. with no TLB the walk has to happen again and fail
    uint32_t vpn1 = (0x8000 >> MEGAPAGE_SHIFT) & 0x3FF;
    memory.write(ROOT_TABLE + vpn1 * 4, 4, 0);

    uint32_t again = 0;
    check(translate(mmu, 0x8000, ACCESS_LOAD, again) == TRANSLATE_PAGE_FAULT,
          "every translation walks the tables again");
}

static void test_the_tlb_evicts_least_recently_used()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    map_page(memory, 0x8000, 0x5000, PTE_READ);
    map_page(memory, 0x9000, 0x6000, PTE_READ);
    map_page(memory, 0xA000, 0x7000, PTE_READ);
    enable_translation(csrs, ROOT_TABLE);

    // only two slots
    MMU mmu(memory, 0, csrs, true, 2, EVICT_LRU);

    uint32_t physical = 0;

    translate(mmu, 0x8000, ACCESS_LOAD, physical);
    translate(mmu, 0x9000, ACCESS_LOAD, physical);

    // touching the first one again makes the second the stale one
    translate(mmu, 0x8000, ACCESS_LOAD, physical);

    translate(mmu, 0xA000, ACCESS_LOAD, physical);

    // wipe the tables so only remembered translations can work
    uint32_t vpn1 = (0x8000 >> MEGAPAGE_SHIFT) & 0x3FF;
    memory.write(ROOT_TABLE + vpn1 * 4, 4, 0);

    uint32_t kept = 0;
    check(translate(mmu, 0x8000, ACCESS_LOAD, kept) == TRANSLATE_OK,
          "the recently used translation is kept");

    uint32_t gone = 0;
    check(translate(mmu, 0x9000, ACCESS_LOAD, gone) == TRANSLATE_PAGE_FAULT,
          "and the stale one was thrown out");
}

static void test_the_tlb_can_evict_first_in_first_out()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    map_page(memory, 0x8000, 0x5000, PTE_READ);
    map_page(memory, 0x9000, 0x6000, PTE_READ);
    map_page(memory, 0xA000, 0x7000, PTE_READ);
    enable_translation(csrs, ROOT_TABLE);

    MMU mmu(memory, 0, csrs, true, 2, EVICT_FIFO);

    uint32_t physical = 0;

    translate(mmu, 0x8000, ACCESS_LOAD, physical);
    translate(mmu, 0x9000, ACCESS_LOAD, physical);

    // FIFO does not care that the first one was used again
    translate(mmu, 0x8000, ACCESS_LOAD, physical);

    translate(mmu, 0xA000, ACCESS_LOAD, physical);

    uint32_t vpn1 = (0x8000 >> MEGAPAGE_SHIFT) & 0x3FF;
    memory.write(ROOT_TABLE + vpn1 * 4, 4, 0);

    uint32_t gone = 0;
    check(translate(mmu, 0x8000, ACCESS_LOAD, gone) == TRANSLATE_PAGE_FAULT,
          "FIFO throws out whatever came in first");
}

static void test_flushing_everything()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    map_page(memory, 0x8000, 0x5000, PTE_READ);
    enable_translation(csrs, ROOT_TABLE);

    MMU mmu(memory, 0, csrs, true, 8, EVICT_LRU);

    uint32_t physical = 0;
    translate(mmu, 0x8000, ACCESS_LOAD, physical);

    mmu.flush_all();

    // wipe the tables. with nothing remembered the walk has to fail
    uint32_t vpn1 = (0x8000 >> MEGAPAGE_SHIFT) & 0x3FF;
    memory.write(ROOT_TABLE + vpn1 * 4, 4, 0);

    uint32_t again = 0;
    check(translate(mmu, 0x8000, ACCESS_LOAD, again) == TRANSLATE_PAGE_FAULT,
          "a flush throws out every translation");
}

static void test_flushing_one_address()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    map_page(memory, 0x8000, 0x5000, PTE_READ);
    map_page(memory, 0x9000, 0x6000, PTE_READ);
    enable_translation(csrs, ROOT_TABLE);

    MMU mmu(memory, 0, csrs, true, 8, EVICT_LRU);

    uint32_t physical = 0;
    translate(mmu, 0x8000, ACCESS_LOAD, physical);
    translate(mmu, 0x9000, ACCESS_LOAD, physical);

    mmu.flush_address(0x8000);

    // wipe the tables so only remembered translations work
    uint32_t vpn1 = (0x8000 >> MEGAPAGE_SHIFT) & 0x3FF;
    memory.write(ROOT_TABLE + vpn1 * 4, 4, 0);

    uint32_t flushed = 0;
    check(translate(mmu, 0x8000, ACCESS_LOAD, flushed) == TRANSLATE_PAGE_FAULT,
          "the flushed address has to walk again");

    uint32_t kept = 0;
    check(translate(mmu, 0x9000, ACCESS_LOAD, kept) == TRANSLATE_OK,
          "and the other one is still remembered");
}

static void test_a_translation_past_memory_is_an_access_fault()
{
    RAM memory(4096);
    CSRFile csrs(0, true);

    // the tables themselves are past the end of this memory
    enable_translation(csrs, 0x10000);

    MMU mmu(memory, 0, csrs, true, 8, EVICT_LRU);

    uint32_t physical = 0;
    check(translate(mmu, 0x8000, ACCESS_LOAD, physical) == TRANSLATE_ACCESS_FAULT,
          "a page table outside memory is an access fault");
}

static void test_translation_reads_through_the_cache()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    map_page(memory, 0x8000, 0x5000, PTE_READ);
    enable_translation(csrs, ROOT_TABLE);

    CacheConfig config;
    config.type = CACHE_DIRECT_MAPPED;
    config.size = 1024;
    config.block_exponent = 4;
    config.write_policy = WRITE_THROUGH;
    config.eviction_policy = EVICT_LRU;

    Cache cache(config, memory, 0, LATENCY_L1);
    MMU mmu(memory, &cache, csrs, true, 0, EVICT_LRU);

    uint32_t physical = 0;
    check(translate(mmu, 0x8000, ACCESS_LOAD, physical) == TRANSLATE_OK,
          "a walk through the cache works");
    check(physical == 0x5000, "and gives the right answer");
    check(cache.contains(ROOT_TABLE), "with the page table line kept in cache");
}

static void test_a_cached_walk_is_cheaper_the_second_time()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);

    map_page(memory, 0x8000, 0x5000, PTE_READ);
    enable_translation(csrs, ROOT_TABLE);

    CacheConfig config;
    config.type = CACHE_DIRECT_MAPPED;
    config.size = 1024;
    config.block_exponent = 4;
    config.write_policy = WRITE_THROUGH;
    config.eviction_policy = EVICT_LRU;

    Cache cache(config, memory, 0, LATENCY_L1);

    // no TLB, so every translation walks and the cache is what makes the
    // second one cheaper
    MMU mmu(memory, &cache, csrs, true, 0, EVICT_LRU);

    uint32_t physical = 0;

    uint32_t first = 0;
    mmu.translate(0x8000, ACCESS_LOAD, physical, first);

    uint32_t second = 0;
    mmu.translate(0x8000, ACCESS_LOAD, physical, second);

    check(second < first, "the page table lines are cached after the first walk");
}

static void test_a_new_satp_empties_the_tlb()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);
    MMU mmu(memory, 0, csrs, true, 8, EVICT_LRU);

    clear_table(memory, ROOT_TABLE);
    clear_table(memory, LEAF_TABLE);
    map_page(memory, 0x5000, 0x9000, PTE_READ);
    enable_translation(csrs, ROOT_TABLE);

    uint32_t physical = 0;
    translate(mmu, 0x5123, ACCESS_LOAD, physical);

    // a second set of tables at a different root maps the same page
    // somewhere else
    const uint32_t OTHER_ROOT = 0x3000;
    const uint32_t OTHER_LEAF = 0x4000;
    clear_table(memory, OTHER_ROOT);
    clear_table(memory, OTHER_LEAF);
    memory.write(OTHER_ROOT + 0, 4, make_pte(OTHER_LEAF >> PAGE_SHIFT, PTE_VALID));
    memory.write(OTHER_LEAF + 5 * 4, 4, make_pte(0xA, PTE_VALID | PTE_READ));
    enable_translation(csrs, OTHER_ROOT);

    check(translate(mmu, 0x5123, ACCESS_LOAD, physical) == TRANSLATE_OK &&
              physical == 0xA123,
          "switching satp uses the new tables rather than the old TLB entry");
}

static void test_a_misaligned_megapage_faults()
{
    RAM memory(1 << 20);
    CSRFile csrs(0, true);
    MMU mmu(memory, 0, csrs, true, 8, EVICT_LRU);

    clear_table(memory, ROOT_TABLE);

    // a level 1 leaf whose PPN[0] is not zero
    memory.write(ROOT_TABLE, 4, make_pte(0x1, PTE_VALID | PTE_READ));
    enable_translation(csrs, ROOT_TABLE);

    uint32_t physical = 0;
    check(translate(mmu, 0x1000, ACCESS_LOAD, physical) == TRANSLATE_PAGE_FAULT,
          "a megapage not on a four mebibyte boundary is a page fault");
}

int main()
{
    test_the_mmu_off_leaves_addresses_alone();
    test_satp_cleared_leaves_addresses_alone();
    test_a_bypassed_address_is_still_bounds_checked();

    test_a_two_level_walk();
    test_the_offset_is_carried_through();
    test_different_pages_map_differently();

    test_an_invalid_entry_is_a_page_fault();
    test_an_invalid_leaf_is_a_page_fault();
    test_no_leaf_by_the_last_level_is_a_page_fault();

    test_permission_bits_are_checked();
    test_a_writable_page_allows_stores();
    test_an_executable_page_allows_fetches();

    test_a_megapage_stops_at_the_first_level();
    test_a_megapage_carries_its_whole_offset();

    test_a_tlb_hit_does_not_need_the_tables();
    test_a_tlb_hit_costs_nothing();
    test_a_bypassed_translation_costs_nothing();
    test_the_tlb_can_be_turned_off();
    test_the_tlb_evicts_least_recently_used();
    test_the_tlb_can_evict_first_in_first_out();
    test_flushing_everything();
    test_flushing_one_address();
    test_a_new_satp_empties_the_tlb();
    test_a_misaligned_megapage_faults();

    test_a_translation_past_memory_is_an_access_fault();
    test_translation_reads_through_the_cache();
    test_a_cached_walk_is_cheaper_the_second_time();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}