#pragma once
#include <stddef.h>


void *malloc(size_t sz);
void *calloc(size_t n, size_t sz);
void free(void *m);
void heap_print_stats(void);
void heap_init(unsigned long pages);

