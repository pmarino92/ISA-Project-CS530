#include <symbols.h>
#include <page.h>
#include <malloc.h>
#include <lib.h>
#include <mmu.h>

int main() {
    int i;
    int p;
    uintptr_t *inst = (uintptr_t *)0xdeadbee0UL;
    MmuTableSv32 *root = mmu_table_new();

    mmu_map_range(root, sym_start(memory), sym_end(memory), sym_start(memory), PB_R | PB_W | PB_X);

    mmu_map(root, 0xdeadb000UL, 0x16000UL, PB_R | PB_W);
    mmu_map(root, 0xdeadc000UL, 0x26000UL, PB_R | PB_W);
    satp_write(satp_create(100, root));
    // We are virtual here

    for (i = 0;i < 1094;i+=1) {
        inst[i] = i + 1;
    }

    p = 0;
    for (i = 0;i < 4 * 1024;i+=1) {
        printf("%4d ", inst[i]);
        if (++p >= 20) {
            p = 0;
            printf("\n");
        }
    }

    return 0;
}


