#include <lib.h>
#include <symbols.h>
#include <page.h>

int main() {
    printf("%u/%u.\n", pages_taken(), pages_free());
    void *ptr = page_znalloc(10);
    printf("%u/%u.\n", pages_taken(), pages_free());
    page_free(ptr);
    printf("%u/%u.\n", pages_taken(), pages_free());
}
