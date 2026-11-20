#include <symbols.h>
#include <page.h>
#include <malloc.h>

extern "C" {
    void libtinyc_init(void);
}

void libtinyc_init(void) {
    page_init();
    heap_init(128);
}
