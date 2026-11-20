#include <symbols.h>
#include <page.h>
#include <malloc.h>
#include <lib.h>
#include <mmu.h>

int main() {
    int i;
    int p;
    unsigned int *inst = (unsigned int *)0xdeadbee0;
    MmuTableSv32 *root = mmu_table_new();

    mmu_map_range(root, sym_start(memory), sym_end(memory), sym_start(memory), PB_R | PB_W | PB_X);

    mmu_map(root, 0xdeadb000, 0x16000, PB_R | PB_W);
    mmu_map(root, 0xdeadc000, 0x26000, PB_R | PB_W);
    satp_write(satp_create(100, root));

    if (start_hart(1, 0, 0, 0) < 0) {
        printf("HART 1 failed to start!");
    }
    return 0;
}


