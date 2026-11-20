#include <malloc.h>
#include <lib.h>
#include <page.h>
#include <symbols.h>

int main() {
    unsigned long *v;

    printf("[MEMORY]: 0x%08lx -> 0x%08lx\n", sym_start(memory), sym_end(memory));
    printf("[TEXT]  : 0x%08lx -> 0x%08lx\n", sym_start(text), sym_end(text));
    printf("[BSS]   : 0x%08lx -> 0x%08lx\n", sym_start(bss), sym_end(bss));
    printf("[RODATA]: 0x%08lx -> 0x%08lx\n", sym_start(rodata), sym_end(rodata));
    printf("[DATA]  : 0x%08lx -> 0x%08lx\n", sym_start(data), sym_end(data));
    printf("[HEAP]  : 0x%08lx -> 0x%08lx\n", sym_start(heap), sym_end(heap));
    printf("[STACK] : 0x%08lx -> 0x%08lx\n", sym_start(stack), sym_end(stack));

    heap_print_stats();
    v = (unsigned long *)malloc(sizeof(*v));
    heap_print_stats();
    printf("%p\n", v);
    *v = 10;
}
