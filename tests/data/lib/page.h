#pragma once

#include <stdint.h>

#define PAGE_SIZE 4096

void page_init(void);
void *page_nalloc(uint32_t pages);
void *page_znalloc(uint32_t pages);
void page_free(void *addr);
uint32_t pages_taken(void);
uint32_t pages_free(void);

#define page_alloc()  page_nalloc(1)
#define page_zalloc() page_znalloc(1)
