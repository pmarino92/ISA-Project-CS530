#include <lib.h>
#include <symbols.h>
#include <page.h>
#include <cstddef>
#include <cstdint>
#include <bits.h>

#define TAKEN_BIT    2
#define LAST_BIT     1

#define NUM_BK_BYTES ALIGN_UP_POT(ALIGN_UP_POT(g_pages, 4) / 4, PAGE_SIZE)
#define NUM_BK_PAGES (NUM_BK_BYTES / PAGE_SIZE)
#define BYTE(p)      ((p) / 4)
#define BITS(p)      (2 * ((p) % 4))
#define IS_TAKEN(p)  ((g_pool[BYTE(p)] >> BITS(p)) & TAKEN_BIT)
#define IS_LAST(p)   ((g_pool[BYTE(p)] >> BITS(p)) & LAST_BIT)
#define SET_TAKEN(p) (g_pool[BYTE(p)] |= TAKEN_BIT << BITS(p))
#define SET_LAST(p)  (g_pool[BYTE(p)] |= LAST_BIT << BITS(p))
#define CLR_TAKEN(p) (g_pool[BYTE(p)] &= ~(TAKEN_BIT << BITS(p)))
#define CLR_LAST(p)  (g_pool[BYTE(p)] &= ~(LAST_BIT << BITS(p)))

static char *g_pool;
static uint32_t g_pages;

void page_init(void)
{
    uint64_t s = ALIGN_UP_POT(sym_start(heap), PAGE_SIZE);
    uint64_t e = ALIGN_DOWN_POT(sym_end(heap), PAGE_SIZE);

    if (e > s) {
        g_pool  = (char *)sym_start(heap);
        g_pages = (e - s) / PAGE_SIZE;

        memset(g_pool, 0, NUM_BK_BYTES);
    }
}

void *page_nalloc(uint32_t pages)
{
    uint32_t i;
    uint32_t s;
    uint32_t c;

    for (c = 0, i = s = NUM_BK_PAGES; i < g_pages; i++) {
        if (IS_TAKEN(i)) {
            c = 0;
            s = i + 1;
        }
        else {
            c += 1;
            if (c >= pages) {
                for (i = 0; i < c; i++) {
                    SET_TAKEN(s + i);
                }
                SET_LAST(s + c - 1);
                // DEBUGF("allocated 0x%08lx (page #%u).\n", g_pool + s * PAGE_SIZE, s);
                return g_pool + s * PAGE_SIZE;
            }
        }
    }
    return NULL;
}

void *page_znalloc(uint32_t pages)
{
    void *m = page_nalloc(pages);
    if (!m) {
        return NULL;
    }
    return memset(m, 0, pages * PAGE_SIZE);
}

void page_free(void *addr)
{
    uint64_t a = (uint64_t)addr;
    if (a < sym_start(heap) || a > sym_end(heap)) {
        // ERRORF("tried to free %p [0x%08lx..0x%08lx].\n", a, sym_start(heap), sym_end(heap));
        return;
    }
    uint64_t p = (int)((uint64_t)addr - (uint64_t)g_pool) / PAGE_SIZE;
    uint32_t i;

    // DEBUGF("free 0x%08lx (page #%lu)\n", addr, p);

    for (i = p; i < g_pages; i++) {
        CLR_TAKEN(i);
        if (IS_LAST(i)) {
            CLR_LAST(i);
            break;
        }
    }
}

uint32_t pages_taken(void)
{
    uint32_t ret = 0;
    uint32_t i;

    for (i = NUM_BK_PAGES; i < g_pages; i++) {
        if (IS_TAKEN(i)) {
            ret += 1;
        }
    }
    return ret;
}

uint32_t pages_free(void)
{
    uint32_t ret = 0;
    uint32_t i;

    for (i = NUM_BK_PAGES; i < g_pages; i++) {
        if (!IS_TAKEN(i)) {
            ret += 1;
        }
    }
    return ret;
}
