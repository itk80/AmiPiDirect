/* SPDX-License-Identifier: MPL-2.0 */
/* Host test of table.h. With arguments: the first 4096 blocks of a real Amiga disk, and an AmigaOS 4.1 CD image. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "table.h"

static uint8_t now[AREA * BLOCK], a[AREA * BLOCK], b[AREA * BLOCK], disk[AREA * BLOCK];

static int same_table(const struct table *x, const struct table *y)
{
    if (x->count != y->count || x->fs_count != y->fs_count || x->headers != y->headers) return 0;
    for (int i = 0; i < x->count; i++)
        if (strcmp(x->part[i].name, y->part[i].name) || x->part[i].low != y->part[i].low || x->part[i].high != y->part[i].high ||
            x->part[i].dostype != y->part[i].dostype || x->part[i].flags != y->part[i].flags || x->part[i].pri != y->part[i].pri)
            return 0;
    return 1;
}

/* The file system blocks, in order, without their links: a change must carry them over as they are */
static uint32_t payload(const uint8_t *area, const struct table *t)
{
    uint32_t sum = 0;
    for (int i = 0; i < t->fs_count; i++)
        for (unsigned k = 5; k < BLOCK / 4; k++)
            if (!(i < t->headers && k == 18)) sum = sum * 31 + get(area + t->fs[i] * BLOCK, k);
    return sum;
}

/* Every write of a change, one block at a time, as a power cut after any of them would leave the disk: the table
   on it is always whole, the old one up to the write of block 0 and the new one after it */
static uint32_t change(const struct table *old, const struct table *want)
{
    struct plan p;
    struct table t, final;
    uint32_t block, n = 0;
    int image;
    const uint32_t before = payload(now, old);

    assert(!table_images(now, old, want, a, b, &p));
    memcpy(disk, now, sizeof(disk));
    for (uint32_t i = 0; plan_step(&p, i, &block, &image); i++, n++) {
        memcpy(disk + block * BLOCK, (image ? b : a) + block * BLOCK, BLOCK);
        assert(!table_read(disk, AREA, &t));
        assert(same_table(&t, i < p.n ? old : want));
        assert(payload(disk, &t) == before);
    }
    assert(!memcmp(disk, b, sizeof(disk)));
    assert(!table_read(disk, AREA, &final));
    /* Media Toolbox order: block 0, the partitions, the file systems, nothing behind them */
    assert(final.high == (uint32_t)want->count + old->fs_count);
    for (int i = 0; i < final.count; i++) assert(get(disk + (1 + i) * BLOCK, 0) == ID_PART);
    for (int i = 0; i < final.fs_count; i++) assert(final.fs[i] == 1 + final.count + i);
    for (uint32_t i = final.high + 1; i <= p.clear; i++)
        for (unsigned k = 0; k < BLOCK; k++) assert(!disk[i * BLOCK + k]);
    for (uint32_t i = p.clear + 1; i < AREA; i++) assert(!memcmp(disk + i * BLOCK, now + i * BLOCK, BLOCK));
    memcpy(now, disk, sizeof(now));
    return n;
}

static void block_at(uint32_t number, uint32_t id, uint32_t next, uint32_t fill)
{
    uint8_t *p = now + number * BLOCK;
    memset(p, 0, BLOCK);
    set(p, 0, id); set(p, 1, 128); set(p, 3, 7); set(p, 4, next);
    for (unsigned k = 5; k < 128; k++) set(p, k, fill + k);
    sum_fix(p);
}

static void made(void)
{
    struct table t, want;
    struct gap gaps[PARTS + 1];
    char name[8];

    memset(now, 0, sizeof(now));
    assert(!table_new(now, 4 * 128 * 16 - 1));
    assert(table_new(now, 8u << 21));                   /* 8 GiB */
    assert(!table_read(now, AREA, &t));
    assert(t.cylinders == 8192 && t.cyl_blocks == 2048 && t.lo_cyl == 2 && t.reserved_hi == 4095 && !t.count && !t.high);
    assert(table_gaps(&t, gaps, PARTS + 1) == 1 && gaps[0].low == 2 && gaps[0].high == 8191);

    /* three partitions on an empty disk */
    want = t;
    name_free(&want, 0, 0, name);
    assert(!strcmp(name, "DH0") && table_add(&want, &gaps[0], cyl_of_mib(&want, 1024), name, 0x444f5307) == 0);
    want.part[0].flags = PART_BOOTABLE; want.part[0].pri = 5;
    assert(table_gaps(&want, gaps, PARTS + 1) == 1 && gaps[0].low == 1026);
    name_free(&want, 0, 0, name);
    assert(!strcmp(name, "DH1") && table_add(&want, &gaps[0], 2000, name, 0x53465302) == 1);
    assert(table_gaps(&want, gaps, PARTS + 1) == 1);
    assert(table_add(&want, &gaps[0], 0xffffffffu, "Data", 0x53465300) == 2 && want.part[2].high == 8191);
    assert(!table_gaps(&want, gaps, PARTS + 1));
    assert(change(&t, &want) == 2 * 4 + 3);             /* 3 blocks and block 0, twice; the first copy (4..6) blanked */
    assert(!table_read(now, AREA, &t) && t.count == 3 && t.part[0].pri == 5 && t.part[0].flags == PART_BOOTABLE);
    assert(get(now + BLOCK, 43) == 80 && get(now + BLOCK, 46) == 0xfffffffe && get(now + BLOCK, 38) == 2);

    /* file systems in the table, out of order on the disk: FSHD 9 -> FSHD 4; LSEG 7 -> 12 and LSEG 5 */
    block_at(9, ID_FSHD, 4, 100); set(now + 9 * BLOCK, 18, 7); sum_fix(now + 9 * BLOCK);
    block_at(4, ID_FSHD, RDB_END, 200); set(now + 4 * BLOCK, 18, 5); sum_fix(now + 4 * BLOCK);
    block_at(7, ID_LSEG, 12, 300); block_at(12, ID_LSEG, RDB_END, 400); block_at(5, ID_LSEG, RDB_END, 500);
    set(now, 8, 9); set(now, 38, 12); sum_fix(now);
    assert(!table_read(now, AREA, &t) && t.fs_count == 5 && t.headers == 2 && t.high == 12);

    /* the middle one goes, the last one grows into its place: not possible (it starts behind it), so it shrinks */
    want = t;
    table_delete(&want, 1);
    assert(want.count == 2 && !strcmp(want.part[1].name, "Data") && want.part[1].from == 2);
    assert(!table_resize(&want, 0, 8190) && table_resize(&want, 0, 2000) && want.part[0].high == 2001);
    assert(!part_kept(&t, &want.part[0]) && part_kept(&t, &want.part[1]));
    assert(table_keeps(&t, &want, 2) && !table_keeps(&t, &want, 0) && !table_keeps(&t, &want, 1));
    assert(table_gaps(&want, gaps, PARTS + 1) == 1 && gaps[0].low == 2002 && gaps[0].high == 3025);
    assert(change(&t, &want) == 2 * 8 + 12);            /* 7 blocks and block 0, twice; 8..19 blanked */
    assert(!table_read(now, AREA, &t) && t.count == 2 && t.fs_count == 5 && t.high == 7);
    assert(get(now + 3 * BLOCK, 18) == 5 && get(now + 4 * BLOCK, 18) == 7 && get(now + 5 * BLOCK, 4) == 6);

    /* a copy of the table brings a partition back */
    {
        struct table saved = t, back;
        want = t;
        table_delete(&want, 1);
        change(&t, &want);
        assert(!table_read(now, AREA, &t) && t.count == 1);
        set(saved.part[0].raw, 38, 7);                  /* a copy which differs in a partition the disk has: not taken */
        assert(table_restore(&t, &saved, &back) && back.count == 2 && back.part[0].from == 0 && back.part[1].from == BACK);
        assert(get(back.part[0].raw, 38) == 2 && table_keeps(&t, &back, 0));
        change(&t, &back);
        assert(!table_read(now, AREA, &t) && same_table(&t, &saved));
        saved.cylinders++;
        assert(!table_restore(&t, &saved, &back));
    }

    /* what is refused */
    want = t; want.part[1].low = 2001;
    assert(table_check(&want) && table_images(now, &t, &want, a, b, &(struct plan){ 0 }));
    want = t; strcpy(want.part[1].name, "dh0"); assert(table_check(&want));
    want = t; strcpy(want.part[1].name, "A B"); assert(table_check(&want));
    want = t; want.part[1].name[0] = 0; assert(table_check(&want));
    want = t; want.part[1].high = 8192; assert(table_check(&want));
    want = t; want.part[0].pri = 128; assert(table_check(&want));
    want = t; want.part[0].low = 1; assert(table_check(&want));
    want = t; strcpy(want.part[0].name, "System"); assert(!table_check(&want) && !table_keeps(&t, &want, 0));

    /* a reserved area with no room for the second copy */
    set(now, 33, 12); sum_fix(now);
    assert(!table_read(now, AREA, &t));
    want = t;
    assert(table_images(now, &t, &want, a, b, &(struct plan){ 0 }));
    set(now, 33, 4095); sum_fix(now);

    /* damage is seen */
    assert(!table_read(now, AREA, &t));
    set(now, 10, 3); sum_fix(now); assert(table_read(now, AREA, &t));                   /* boot code blocks */
    set(now, 10, 0); sum_fix(now); assert(!table_read(now, AREA, &t));
    set(now, 10, RDB_END); set(now, 16, 0x400000); sum_fix(now); assert(table_read(now, AREA, &t));     /* over 2 TiB */
    set(now, 16, 8192); sum_fix(now); assert(!table_read(now, AREA, &t));
    set(now + BLOCK, 1, 6); sum_fix(now + BLOCK); assert(table_read(now, AREA, &t));    /* a sum over 6 longs only */
    set(now + BLOCK, 1, 64); sum_fix(now + BLOCK); assert(!table_read(now, AREA, &t));
    memcpy(a, now, BLOCK); memset(now, 0, BLOCK); memcpy(now + 9 * BLOCK, a, BLOCK);
    assert(strstr(table_read(now, AREA, &t), "not in the first block"));                 /* a table which starts later */
    memset(now + 9 * BLOCK, 0, BLOCK); memcpy(now, a, BLOCK); assert(!table_read(now, AREA, &t));
    now[2 * BLOCK + 200] ^= 1; assert(table_read(now, AREA, &t)); now[2 * BLOCK + 200] ^= 1;
    set(now + BLOCK, 4, 1); sum_fix(now + BLOCK); assert(table_read(now, AREA, &t));     /* a chain onto itself */
    memset(now, 0, BLOCK); assert(table_read(now, AREA, &t));
}

static void texts(void)
{
    char s[32];
    struct table t = { .cyl_blocks = 2048 };
    size_text(s, s + 31, 512 * 1024); assert(!strcmp(s, "512 KB"));
    size_text(s, s + 31, 126u << 20); assert(!strcmp(s, "126 MB"));
    size_text(s, s + 31, 4188000000ull); assert(!strcmp(s, "3.9 GB"));
    size_text(s, s + 31, 31914983424ull); assert(!strcmp(s, "29.7 GB"));
    size_text(s, s + 31, 128ull << 30); assert(!strcmp(s, "128 GB"));
    dostype_text(s, s + 31, 0x444f5307); assert(!strcmp(s, "FFS, long names"));
    dostype_text(s, s + 31, 0x444f5303); assert(!strcmp(s, "DOS\\3"));
    assert(cyl_of_mib(&t, 100) == 100 && cyl_of_mib(&t, 0) == 1 && mib_of_cyl(&t, 100) == 100);
    t.cyl_blocks = 8192; assert(cyl_of_mib(&t, 1) == 1 && cyl_of_mib(&t, 5) == 2 && mib_of_cyl(&t, 2) == 8);
    assert(name_ok("DH0") && name_ok("Work_2.a-b") && !name_ok("") && !name_ok("a:b") && !name_ok("a/b") &&
           !name_ok("0123456789012345678901234567890"));
    assert(dm_caps(0x444d0103) == 3 && !dm_caps(0) && !dm_caps(0x444d0203) && dm_command(DM_BEGIN, 0) == 0x444d0100);
}

/* ---- a CD image ---- */

static uint8_t cd[24 * 2048];
static FILE *cd_file;

static int cd_read(void *context, uint32_t sector, uint8_t *to)
{
    (void)context;
    if (cd_file) return !fseeko(cd_file, (off_t)sector * 2048, SEEK_SET) && fread(to, 2048, 1, cd_file) == 1;
    if (sector >= 24) return 0;
    memcpy(to, cd + sector * 2048, 2048);
    return 1;
}

static uint8_t *cd_entry(uint8_t *p, const char *name, uint32_t extent, uint32_t size, int dir)
{
    const unsigned n = strlen(name), length = (33 + n + 1) & ~1u;
    p[0] = length; p[2] = extent; p[3] = extent >> 8; p[10] = size; p[11] = size >> 8; p[12] = size >> 16;
    p[25] = dir ? 2 : 0; p[32] = n;
    memcpy(p + 33, name, n);
    return p + length;
}

static void iso(void)
{
    struct iso_entry e, root;
    uint8_t *p;
    uint32_t offset = 0;
    int n = 0;

    assert(!iso_root(cd_read, 0, &root));
    cd[16 * 2048] = 1; memcpy(cd + 16 * 2048 + 1, "CD001", 5); cd[16 * 2048 + 129] = 8;
    cd_entry(cd + 16 * 2048 + 156, "\0", 18, 2048, 1);
    cd[16 * 2048 + 156 + 32] = 1;
    p = cd_entry(cd + 18 * 2048, "\0", 18, 2048, 1); p[-2] = 0; p[-34 + 32] = 1;         /* itself */
    p = cd_entry(p, "\1", 18, 2048, 1); p[-34 + 32] = 1;                                 /* its parent */
    p = cd_entry(p, "README;1", 21, 5, 0);
    cd_entry(p, "Devs", 19, 4096, 1);
    /* a directory of two sectors: the first ends early, the entry is in the second */
    cd_entry(cd + 19 * 2048, "DosDrivers", 22, 2048, 1);
    cd_entry(cd + 20 * 2048, "diskimage.device", 23, 46220, 0);
    memcpy(cd + 21 * 2048, "hello", 5);
    assert(iso_root(cd_read, 0, &root) && root.extent == 18);
    while (iso_next(cd_read, 0, &root, &offset, &e) == 1) n++;
    assert(n == 2);
    assert(iso_find(cd_read, 0, "readme", &e) && !e.dir && e.extent == 21 && e.size == 5);
    assert(iso_find(cd_read, 0, "Devs/DISKIMAGE.device", &e) && e.extent == 23 && e.size == 46220);
    assert(iso_find(cd_read, 0, "Devs/DosDrivers", &e) && e.dir);
    assert(!iso_find(cd_read, 0, "Devs/none", &e) && !iso_find(cd_read, 0, "README/x", &e));
    cd[19 * 2048] = 20; assert(!iso_find(cd_read, 0, "Devs/diskimage.device", &e));      /* an entry too short */
}

#include "mount.h"
int main(int argc, char **argv)
{
    {
        static struct table t = { .heads=16,.sectors=128,.lo_cyl=2,.hi_cyl=25439,.count=1,
            .part={{.name="DH1",.low=2,.high=25439,.dostype=0x444f5307}} };
        uint8_t *b=t.part[0].raw;
        set(b,33,128); set(b,36,1); set(b,38,2); set(b,45,0x7fffffff); set(b,46,0xfffffffe);
        char buf[512];
        assert(mount_spec(buf,sizeof buf,&t,0,2) && strstr(buf,"Activate = 1") && strstr(buf,"Unit = 2\n") && strstr(buf,"HighCyl = 25439\n"));
        assert(!mount_spec(buf,sizeof buf,&t,0,1));
        t.part[0].flags=PART_NOMOUNT;
        assert(!mount_spec(buf,sizeof buf,&t,0,2));
        t.part[0].flags=0; t.part[0].high++;
        assert(!mount_spec(buf,sizeof buf,&t,0,2));
    }
    made();
    texts();
    iso();
    if (argc > 1) {                                     /* a real table: add a partition if there is room, else only read */
        struct table t, want;
        struct gap gaps[PARTS + 1];
        FILE *f = fopen(argv[1], "rb");
        const char *why;
        assert(f && fread(now, 1, sizeof(now), f) == sizeof(now));
        fclose(f);
        why = table_read(now, AREA, &t);
        if (why) { printf("refused: %s\n", why); return 1; }
        printf("table: %d partitions, %d file system blocks, blocks 0..%u of 0..%u in use, %u heads, %u sectors, cylinders %u..%u\n",
               t.count, t.fs_count, t.high, t.reserved_hi, t.heads, t.sectors, t.lo_cyl, t.hi_cyl);
        for (int i = 0; i < t.count; i++) {
            char type[24];
            dostype_text(type, type + 23, t.part[i].dostype);
            printf("  %-6s %8u..%-8u %-20s boot %d pri %d\n", t.part[i].name, t.part[i].low, t.part[i].high, type,
                   (int)(t.part[i].flags & PART_BOOTABLE), (int)t.part[i].pri);
        }
        want = t;
        if (table_gaps(&want, gaps, PARTS + 1)) table_add(&want, &gaps[0], 1, "TEST", 0x53465302);
        else { table_delete(&want, want.count - 1); }
        printf("change: %u writes, every one leaves a whole table\n", change(&t, &want));
        {                                               /* and back, from the table as it was */
            struct table changed, back;
            assert(!table_read(now, AREA, &changed) && table_restore(&changed, &t, &back));
            change(&changed, &back);
            assert(!table_read(now, AREA, &changed) && same_table(&changed, &t));
        }
    }
    if (argc > 2) {
        struct iso_entry e;
        assert((cd_file = fopen(argv[2], "rb")));
        assert(iso_find(cd_read, 0, "Installation-Files/Extras/DiskImage/Devs/diskimage.device", &e) && !e.dir);
        printf("diskimage.device: %u bytes at sector %u\n", e.size, e.extent);
        assert(iso_find(cd_read, 0, "Installation-Files/Extras/DiskImage/C/MountDiskImage", &e) && !e.dir);
        assert(iso_find(cd_read, 0, "Installation-Files/Extras/DiskImage/Devs/DOSDrivers/ICD0.info", &e) && !e.dir);
    }
    puts("PASS");
    return 0;
}
