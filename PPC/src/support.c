/*
    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

/*
    The few C library and cache functions the PowerPC part and the platform call, and the heap handle.
    Written for AmiPiDirect; it takes the place of the Emu68 support.c, of which only these were in the image.
    The member keeps its name (support.c.o) and its place, last of the nine. Test: PPC/support_test.c.
*/

#include "support.h"

void *tlsf;                         /* the heap, set by the platform from tlsf_init_with_memory() */

/* The compiler would otherwise turn these loops into calls of the very functions they are. */
#define PLAIN_LOOP __attribute__((optimize("no-tree-loop-distribute-patterns")))

PLAIN_LOOP void *memcpy(void *dst, const void *src, size_t sz)
{
    uint8_t *d = dst;
    const uint8_t *s = src;

    while (sz--)
        *d++ = *s++;
    return dst;
}

/* As before, memset and bzero leave a null pointer alone. */
PLAIN_LOOP void *memset(void *ptr, int fill, size_t sz)
{
    uint8_t *p = ptr;

    if (p)
        while (sz--)
            *p++ = fill;
    return ptr;
}

void bzero(void *ptr, size_t sz)
{
    memset(ptr, 0, sz);
}

size_t strlen(const char *c)
{
    const char *e = c;

    while (*e)
        e++;
    return e - c;
}

/*
    One cache operation on every line of [addr, addr + length). CTR_EL0 gives the line sizes as log2 of words:
    bits 19:16 for data, bits 3:0 for instructions.
*/
#define CACHE_LINES(ctr_shift, op, after) do {                              \
    uint64_t ctr, top = addr + length;                                      \
    __asm__ volatile("mrs %0, CTR_EL0" : "=r"(ctr));                        \
    uint64_t line = 4u << ((ctr >> (ctr_shift)) & 15);                      \
    __asm__ volatile("dsb sy");                                             \
    for (addr &= ~(line - 1); addr < top; addr += line)                     \
        __asm__ volatile(op ", %0" :: "r"(addr));                           \
    __asm__ volatile(after);                                                \
} while (0)

/* Data written and thrown out of the cache: what a device or another view of the memory then sees is current. */
void arm_flush_cache(uintptr_t addr, uint32_t length)
{
    CACHE_LINES(16, "dc civac", "dsb sy");
}

/* Translated code just written: the processor must not run what it fetched before. */
void arm_icache_invalidate(uintptr_t addr, uint32_t length)
{
    CACHE_LINES(0, "ic ivau", "dsb ish; isb sy");
}

/* Data thrown out without being written back. Limit: EL1 only. */
void arm_dcache_invalidate(uintptr_t addr, uint32_t length)
{
    CACHE_LINES(16, "dc ivac", "dsb sy");
}
