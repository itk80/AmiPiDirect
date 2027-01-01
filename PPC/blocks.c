/*
    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

/*
    The translations the engine holds: found by guest address, listed by guest page so that one page's
    translations can be taken out, and linked: a branch to a fixed guest address jumps straight into the
    translation of that address once it exists.

    Limit: nothing is given back one by one. Blocks and links come from two arrays and the code from one region;
    when any of the three is full the caller flushes all of it (pb_reset). A dropped page leaves its code in the
    region until then.
*/

#include "engine.h"

struct ppc_region pb_region;
struct ppc_jc pb_jc[1 << PPC_JC_BITS];

static struct ppc_block blocks[PPC_MAX_BLOCKS], *hash[PPC_HASH], *pages[PPC_PAGES];
static struct ppc_link links[PPC_MAX_LINKS];
static uint32_t nblocks, nlinks;

#if PPC_COUNTERS
static struct ppc_counters count;
/* The key made last for each hash, plus one. Limit: two keys in turn on one place hide each other, so
   count.again is a floor; a set of all keys would be exact */
static uint32_t made[PPC_HASH];

static void peaks(void)
{
    const uint32_t words = (uint32_t)(pb_region.p - pb_region.base);
    if (words > count.max_words) count.max_words = words;
    if (nblocks > count.max_blocks) count.max_blocks = nblocks;
    if (nlinks > count.max_links) count.max_links = nlinks;
}

void ppc_count(struct ppc_counters *to)
{
    peaks();
    *to = count;
    to->words = (uint32_t)(pb_region.end - pb_region.base);
    to->blocks = PPC_MAX_BLOCKS;
    to->links = PPC_MAX_LINKS;
}
#define COUNT(x) x
#else
#define COUNT(x)
#endif

static inline uint32_t hash_of(uint32_t pc) { return (pc >> 2) & (PPC_HASH - 1); }
static inline uint32_t page_of(uint32_t pc) { return (pc >> 12) & (PPC_PAGES - 1); }

static void jc_clear(void)
{
    /* An empty entry answers for one key like any other, with code that asks the dispatcher */
    for (uint32_t i = 0; i < 1u << PPC_JC_BITS; i++) { pb_jc[i].pc = 0xffffffff; pb_jc[i].code = ppc_stubs.miss; }
}

static void reset(void)
{
    COUNT(peaks());
    memset(hash, 0, sizeof hash);
    memset(pages, 0, sizeof pages);
    nblocks = nlinks = 0;
    jc_clear();
    pb_region.p = pb_region.keep;
    pb_region.generation++;
}

void pb_reset(void)
{
    COUNT(count.flushes[PPC_FLUSH_ASKED]++);
    reset();
}

void pb_reset_full(void)
{
    COUNT(count.flushes[pb_region.end - pb_region.p < PPC_BLOCK_ROOM ? PPC_FLUSH_CODE :
                        nblocks >= PPC_MAX_BLOCKS ? PPC_FLUSH_BLOCKS : PPC_FLUSH_LINKS]++);
    reset();
}

void pb_begin(void)
{
    reset();
    COUNT(memset(&count, 0, sizeof count));
    COUNT(memset(made, 0, sizeof made));
}

void pb_init(void *code, uint32_t bytes, intptr_t delta)
{
    pb_region.base = pb_region.keep = code;
    pb_region.end = (a64 *)code + bytes / 4;
    pb_region.delta = delta;
    pb_begin();
}

struct ppc_block *pb_find(uint32_t pc)
{
    struct ppc_block *b = hash[hash_of(pc)];
    while (b && b->pc != pc) b = b->hnext;
    return b;
}

int pb_room(void)
{
    return nblocks < PPC_MAX_BLOCKS && nlinks + PPC_BLOCK_INSNS + 2 <= PPC_MAX_LINKS
        && pb_region.end - pb_region.p >= PPC_BLOCK_ROOM;
}

struct ppc_block *pb_add(uint32_t pc, uint32_t bytes, a64 *code)
{
    struct ppc_block *b = &blocks[nblocks++];

    COUNT(count.translated++);
    COUNT(count.again += made[hash_of(pc)] == pc + 1);
    COUNT(made[hash_of(pc)] = pc + 1);
    b->pc = pc; b->bytes = bytes; b->code = code; b->in = 0; b->starts = 0; b->words = 0; b->loop = b->copies = 0;
    b->hnext = hash[hash_of(pc)]; hash[hash_of(pc)] = b;
    b->pnext = pages[page_of(pc)]; pages[page_of(pc)] = b;
    return b;
}

/* Blocks are made one after another in the region, so the array is in the order of their code */
struct ppc_block *pb_at(const a64 *exec)
{
    uint32_t lo = 0, hi = nblocks;

    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        if (blocks[mid].code <= exec) lo = mid + 1; else hi = mid;
    }
    return lo && exec < blocks[lo - 1].code + blocks[lo - 1].words ? &blocks[lo - 1] : 0;
}

struct ppc_link *pb_link_new(a64 *patch, a64 *stub, uint32_t pc)
{
    struct ppc_link *l = &links[nlinks++];

    l->patch = patch; l->stub = stub; l->pc = pc; l->to = 0; l->next = 0;
    return l;
}

static void aim(struct ppc_link *l, a64 *target_exec)
{
    pb_put(l->patch, a_b((int)(target_exec - pb_exec(l->patch))));
    ppc_plat_flush(pb_exec(l->patch), pb_exec(l->patch) + 1);
}

void pb_link(struct ppc_link *l, struct ppc_block *to)
{
    if (l->to) return;
    l->to = to; l->next = to->in; to->in = l;
    aim(l, to->code);
}

void pb_jc_set(uint32_t pc, a64 *code)
{
    struct ppc_jc *j = &pb_jc[(pc >> 2) & ((1u << PPC_JC_BITS) - 1)];
    j->code = code; j->pc = pc;                 /* pc with the mode: the entry answers for that mode only */
}

/* The blocks of one page list whose address agrees with the given one under the mask */
static int drop(uint32_t list, uint32_t address, uint32_t mask)
{
    struct ppc_block **at = &pages[list], *b, **h;
    int any = 0;

    while ((b = *at)) {
        if ((b->pc ^ address) & mask) { at = &b->pnext; continue; }
        for (struct ppc_link *l = b->in; l; l = l->next) { l->to = 0; aim(l, pb_exec(l->stub)); }
        b->in = 0;
        for (h = &hash[hash_of(b->pc)]; *h != b; h = &(*h)->hnext) ;
        *h = b->hnext;
        *at = b->pnext;
        any = 1;
    }
    return any;
}

void pb_drop_page(uint32_t address)
{
    if (drop(page_of(address), address, 0xfffff000)) jc_clear();
}

/* Every page whose number has these low five bits: the pages one 603 tlbie speaks of */
void pb_drop_class(uint32_t tlb_class)
{
    int any = 0;

    for (uint32_t list = tlb_class & 31; list < PPC_PAGES; list += 32) any |= drop(list, tlb_class << 12, 0x1f000);
    if (any) jc_clear();
}
