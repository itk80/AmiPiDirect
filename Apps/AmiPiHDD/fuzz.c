/* SPDX-License-Identifier: MPL-2.0 */
/* Random test of table.h: on random valid tables with scattered blocks, after every single write of a random
   change the disk holds a whole table, the old one up to the write of block 0 and the new one after it.
   Arguments: how many tables (2000), the seed (12345). */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "table.h"

static uint8_t now[AREA * BLOCK], a[AREA * BLOCK], b[AREA * BLOCK], disk[AREA * BLOCK];
static uint32_t rnd_state = 1;
static uint32_t rnd(void) { rnd_state ^= rnd_state << 13; rnd_state ^= rnd_state >> 17; rnd_state ^= rnd_state << 5; return rnd_state; }
static uint32_t upto(uint32_t n) { return n ? rnd() % n : 0; }

static int same_table(const struct table *x, const struct table *y)
{
    if (x->count != y->count || x->fs_count != y->fs_count || x->headers != y->headers) return 0;
    for (int i = 0; i < x->count; i++)
        if (strcmp(x->part[i].name, y->part[i].name) || x->part[i].low != y->part[i].low || x->part[i].high != y->part[i].high ||
            x->part[i].dostype != y->part[i].dostype || x->part[i].flags != y->part[i].flags || x->part[i].pri != y->part[i].pri)
            return 0;
    return 1;
}
static uint32_t payload(const uint8_t *area, const struct table *t)
{
    uint32_t sum = 0;
    for (int i = 0; i < t->fs_count; i++)
        for (unsigned k = 5; k < BLOCK / 4; k++)
            if (!(i < t->headers && k == 18)) sum = sum * 31 + get(area + t->fs[i] * BLOCK, k);
    return sum;
}
static void blk(uint32_t number, uint32_t id, uint32_t next, uint32_t fill)
{
    uint8_t *p = now + number * BLOCK;
    memset(p, 0, BLOCK);
    set(p, 0, id); set(p, 1, 128); set(p, 3, 7); set(p, 4, next);
    for (unsigned k = 5; k < 128; k++) set(p, k, fill * 977 + k);
    sum_fix(p);
}
static long refused, done, steps;

int main(int argc, char **argv)
{
    int iters = argc > 1 ? atoi(argv[1]) : 2000;
    rnd_state = argc > 2 ? atoi(argv[2]) : 12345;
    for (int it = 0; it < iters; it++) {
        struct table t, want, got;
        struct plan p;
        uint32_t heads = 1 + upto(16), sectors = 1 + upto(255), cb = heads * sectors;
        uint32_t reserved = 16 + upto(3)*upto(2000) + upto(200);         /* reserved_hi */
        if (upto(4) == 0) reserved = 4095 + upto(3) * 5000;
        uint32_t lo = reserved / cb + 1, cyls = lo + 50 + upto(5000);
        uint32_t limit = reserved < AREA - 1 ? reserved : AREA - 1;
        int nparts = upto(8), nfs = upto(3);
        /* pick distinct scattered blocks */
        static uint8_t used[AREA]; memset(used, 0, sizeof used);
        uint32_t spread = upto(3) == 0 ? limit : (limit < 40 ? limit : 40 + upto(100) > limit ? limit : 40 + upto(60));
        if (spread > limit) spread = limit;
        #define PICK() ({ uint32_t x; int tries = 0; do { x = 1 + upto(spread); } while (used[x] && ++tries < 10000); if (used[x]) x = 0; else used[x] = 1; x; })
        for (int k = 0; k < AREA * BLOCK; k += 4) { uint32_t r = rnd(); memcpy(now + k, &r, 4); }    /* junk everywhere */
        memset(now, 0, BLOCK);
        set(now, 0, ID_RDSK); set(now, 1, 64); set(now, 3, 7); set(now, 4, BLOCK); set(now, 5, 0x12);
        for (unsigned i = 6; i < 16; i++) set(now, i, RDB_END);
        set(now, 16, cyls); set(now, 17, sectors); set(now, 18, heads); set(now, 32, 0); set(now, 33, reserved);
        set(now, 34, lo); set(now, 35, cyls - 1); set(now, 36, cb);
        uint32_t partblk[8], top = 0; int ok = 1;
        for (int i = 0; i < nparts; i++) { partblk[i] = PICK(); if (!partblk[i]) ok = 0; if (partblk[i] > top) top = partblk[i]; }
        uint32_t at = lo;
        for (int i = 0; ok && i < nparts; i++) {
            uint8_t *q = now + partblk[i] * BLOCK;
            uint32_t low = at + upto(5), high = low + upto(6);
            if (high > cyls - 1) { nparts = i; break; }
            memset(q, 0, BLOCK);
            set(q, 0, ID_PART); set(q, 1, 64); set(q, 3, 7); set(q, 5, upto(4));
            q[36] = 3; q[37] = 'D'; q[38] = 'H'; q[39] = '0' + i;
            set(q, 32, 16 + upto(4)); set(q, 33, 128); set(q, 35, heads); set(q, 36, 1); set(q, 37, sectors); set(q, 38, 2);
            set(q, 41, low); set(q, 42, high); set(q, 43, 80); set(q, 47, (uint32_t)(int32_t)(upto(256)) - 128); set(q, 48, 0x444f5307);
            for (unsigned k = 49; k < 64; k++) set(q, k, rnd());
            at = high + 1;
        }
        for (int i = 0; i < nparts; i++) { uint8_t *q = now + partblk[i] * BLOCK; set(q, 4, i + 1 < nparts ? partblk[i + 1] : RDB_END); sum_fix(q); }
        set(now, 7, nparts ? partblk[0] : RDB_END);
        uint32_t fsh[3]; uint32_t fill = 1;
        for (int i = 0; ok && i < nfs; i++) { fsh[i] = PICK(); if (!fsh[i]) ok = 0; if (fsh[i] > top) top = fsh[i]; }
        for (int i = 0; ok && i < nfs; i++) {
            int segs = upto(12); uint32_t prev = 0, first = RDB_END;
            for (int s = 0; s < segs; s++) {
                uint32_t x = PICK(); if (!x) { ok = 0; break; }
                if (x > top) top = x;
                blk(x, ID_LSEG, RDB_END, fill++);
                if (prev) { set(now + prev * BLOCK, 4, x); sum_fix(now + prev * BLOCK); } else first = x;
                prev = x;
            }
            blk(fsh[i], ID_FSHD, i + 1 < nfs ? fsh[i + 1] : RDB_END, fill++);
            set(now + fsh[i] * BLOCK, 18, first); sum_fix(now + fsh[i] * BLOCK);
        }
        if (!ok) continue;
        set(now, 8, nfs ? fsh[0] : RDB_END);
        { uint32_t h = upto(4); set(now, 38, h == 0 ? 0 : h == 1 ? RDB_END : h == 2 ? top : top + upto(limit - top + 1)); }
        sum_fix(now);
        const char *why = table_read(now, AREA, &t);
        if (why) { fprintf(stderr, "generator made a refused table: %s\n", why); return 1; }
        /* random changes */
        want = t;
        for (int c = upto(6); c > 0; c--) {
            int op = upto(5);
            if (op == 0 && want.count) table_delete(&want, upto(want.count));
            else if (op == 1) { struct gap g[PARTS + 1]; int n = table_gaps(&want, g, PARTS + 1); char nm[8];
                if (n) { name_free(&want, 0, 0, nm); int idx = table_add(&want, &g[upto(n)], 1 + upto(10), nm, 0x53465300); if (idx >= 0) want.part[idx].pri = (int)upto(256) - 128; } }
            else if (op == 2 && want.count) table_resize(&want, upto(want.count), 1 + upto(12));
            else if (op == 3 && want.count) { struct part *q = &want.part[upto(want.count)]; q->flags ^= 1; q->pri = (int)upto(256) - 128; }
            else if (op == 4 && want.count) { struct part *q = &want.part[upto(want.count)]; q->name[0] = 'W'; }
        }
        why = table_images(now, &t, &want, a, b, &p);
        if (why) { refused++; continue; }
        /* bounds */
        uint32_t block; int image; const uint32_t before = payload(now, &t);
        memcpy(disk, now, sizeof disk);
        uint32_t i = 0;
        for (; plan_step(&p, i, &block, &image); i++) {
            assert(block <= limit && block < AREA);
            assert((uint64_t)block < (uint64_t)t.lo_cyl * t.cyl_blocks);
            memcpy(disk + block * BLOCK, (image ? b : a) + block * BLOCK, BLOCK);
            why = table_read(disk, AREA, &got);
            if (why) { printf("it %d step %u/%u block %u: %s (n %u shadow %u clear %u high %u)\n", it, i, p.n, block, why, p.n, p.shadow, p.clear, t.high); return 1; }
            if (!same_table(&got, i < p.n ? &t : &want)) { printf("it %d step %u: wrong table\n", it, i); return 1; }
            if (payload(disk, &got) != before) { printf("it %d step %u: fs payload changed\n", it, i); return 1; }
            /* the raw PART blocks of kept partitions: everything but the link survives */
            if (i >= p.n) for (int k = 0; k < got.count; k++) if (want.part[k].from >= 0) {
                const uint8_t *o = t.part[want.part[k].from].raw, *n2 = got.part[k].raw;
                for (unsigned w = 49; w < 64; w++) if (get(o, w) != get(n2, w)) { printf("it %d: raw of kept partition changed\n", it); return 1; }
            }
            steps++;
        }
        assert(i == 2 * (p.n + 1) + (p.clear > p.n ? p.clear - p.n : 0));
        if (memcmp(disk, b, sizeof disk)) { printf("it %d: final != b\n", it); return 1; }
        for (uint32_t k = p.clear + 1; k < AREA; k++) if (memcmp(disk + k * BLOCK, now + k * BLOCK, BLOCK)) { printf("it %d: block %u beyond clear changed\n", it, k); return 1; }
        done++;
    }
    printf("ok: %ld changes, %ld refused for room, %ld single-block states checked\n", done, refused, steps);
    return 0;
}
