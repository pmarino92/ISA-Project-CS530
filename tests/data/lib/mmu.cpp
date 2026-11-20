#include "mmu.h"
#include "page.h"
#include "bits.h"
#include <cstdint>

MmuTableSv32 *mmu_table_new()
{
    return (MmuTableSv32 *)page_zalloc();
}
void mmu_table_free(MmuTableSv32 *tab)
{
    if (!tab) {
        return;
    }
    uintptr_t i;
    uintptr_t next;
    for (i = 0;i < 1024;i += 1) {
        if ((tab->entries[i] & 0xf) == 1) {
            next = (tab->entries[i] << 2) & ~0xFFF;
            mmu_table_free((MmuTableSv32 *)next);
        }
    }
    page_free(tab);
}
void mmu_map(MmuTableSv32 *tab, uintptr_t vaddr, uintptr_t paddr, uintptr_t bits)
{
    MmuTableSv32 *n;
    uintptr_t vpn[] = {
        (vaddr >> 12) & 0x3FF,
        (vaddr >> 22) & 0x3FF
    };

    uintptr_t ppn[] = {
        (paddr >> 12) & 0x3FF,
        (paddr >> 22) & 0xFFF
    };

    if (1 == (tab->entries[vpn[1]] & 1)) {
        uintptr_t addr = (tab->entries[vpn[1]] << 2) & ~0xFFF;
        tab = (MmuTableSv32 *)addr;
    }
    else {
        n = mmu_table_new();
        uintptr_t a = (uintptr_t)n;
        tab->entries[vpn[1]] = (a >> 2) | PB_V;
        tab = n;
    }
    tab->entries[vpn[0]] = (ppn[1] << 20) | (ppn[0] << 10) | bits | PB_V;
}
void mmu_map_range(MmuTableSv32 *tab, uintptr_t vaddr_start, uintptr_t vaddr_end, uintptr_t paddr, uintptr_t bits)
{
    vaddr_start = ALIGN_DOWN_POT(vaddr_start, PAGE_SIZE);
    vaddr_end   = ALIGN_UP_POT(vaddr_end, PAGE_SIZE);
    uintptr_t pages = (vaddr_end - vaddr_start) / PAGE_SIZE;
    uintptr_t i;

    for (i = 0;i < pages;i += 1) {
        mmu_map(tab, vaddr_start + PAGE_SIZE * i, paddr + PAGE_SIZE * i, bits);
    }
}
uintptr_t mmu_translate(const MmuTableSv32 *tab, uintptr_t vaddr) {
    uintptr_t entry;
    uintptr_t vpn[] = {
        (vaddr >> 12) & 0x3FF,
        (vaddr >> 22) & 0x3FF
    };
    uintptr_t vpo = vaddr & 0xFFF;

    if (0 == (tab->entries[vpn[1]] & 1))
        return -1U;

    if (0 != (tab->entries[vpn[1]] & 0xe)) {
        uintptr_t ppn1 = (tab->entries[vpn[1]] >> 20) & 0xFFF;
        return (ppn1 << 22) | (vpn[0] << 12) | vpo;
    }

    entry = (tab->entries[vpn[1]] << 2) & ~0xFFF;
    tab = (MmuTableSv32 *)entry;

    if (0 == (tab->entries[vpn[0]] & 1))
        return -1;

    if (0 != (tab->entries[vpn[0]] & 0xe)) {
        uintptr_t ppn1 = (tab->entries[vpn[0]] >> 20) & 0xFFF;
        uintptr_t ppn0 = (tab->entries[vpn[0]] >> 10) & 0x3FF;
        return (ppn1 << 22) | (ppn0 << 12) | vpo;
    }

    return -1;
}

// SFENCE (TLB Management)
void sfence_all()
{
    __asm__ volatile("sfence.vma");
}
void sfence_both(uintptr_t vaddr, uintptr_t asid)
{
    __asm__ volatile("sfence.vma %0, %1" : :"r"(vaddr), "r"(asid));
}
void sfence_vaddr(uintptr_t vaddr)
{
    __asm__ volatile("sfence.vma %0, zero" : : "r"(vaddr));
}
void sfence_asid(uintptr_t asid)
{
    __asm__ volatile("sfence.vma zero, %0" : : "r"(asid));
}

// Supervisor Address Translation and Protection Register
void satp_write(uintptr_t satpreg)
{
    __asm__ volatile(".option push\n.option arch, +zicsr\n"
                     "csrw 0x180, %0\n.option pop" ::"r"(satpreg));
}
uintptr_t satp_read()
{
    uintptr_t ret;
    __asm__ volatile(".option push\n.option arch, +zicsr\n"
                     "csrr %0, 0x180\n.option pop" : "=r"(ret));
    return ret;
}
uintptr_t satp_create(uintptr_t asid, const MmuTableSv32 *table_addr)
{
    return (1 << 31) | ((asid & 0x1FF) << 22) | (((uintptr_t)table_addr >> 12) & 0x3FFFFF);
}
void satp_clear()
{
    __asm__ volatile(".option push\n.option arch, +zicsr\n"
                     "csrw 0x180, zero\n.option pop");
}
