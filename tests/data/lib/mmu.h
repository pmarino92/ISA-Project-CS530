#pragma once

#include <cstdint>

// Represents one page table
typedef struct MmuTableSv32 {
    uintptr_t entries[1024];
} MmuTableSv32;

// Permission and valid bits.
typedef enum MmuEntryBits {
    PB_V = 1 << 0,
    PB_R = 1 << 1,
    PB_W = 1 << 2,
    PB_X = 1 << 3,
    PB_U = 1 << 4,
    PB_G = 1 << 5,
    PB_A = 1 << 6,
    PB_D = 1 << 7
} MmuEntryBits;

// MMU Table Management
struct MmuTableSv32 *mmu_table_new();
void mmu_table_free(MmuTableSv32 *tab);
void mmu_map(MmuTableSv32 *tab, uintptr_t vaddr, uintptr_t paddr, uintptr_t bits);
void mmu_map_range(MmuTableSv32 *tab, uintptr_t vaddr_start, uintptr_t vaddr_end, uintptr_t paddr, uintptr_t bits);
uintptr_t mmu_translate(const MmuTableSv32 *tab, uintptr_t vaddr);

// SATP register
uintptr_t satp_create(uintptr_t asid, const MmuTableSv32 *table_addr);
void satp_write(uintptr_t satpreg);
uintptr_t satp_read();
void satp_clear();

// SFENCE for TLB managemetn
void sfence_all();
void sfence_both(uintptr_t vaddr, uintptr_t asid);
void sfence_vaddr(uintptr_t vaddr);
void sfence_asid(uintptr_t asid);


