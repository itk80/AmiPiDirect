/* SPDX-License-Identifier: MPL-2.0 */
/*
 * AmiPiHDD, the part without AmigaOS: the partition table of an Amiga disk (RigidDiskBlock and its PART, FSHD and
 * LSEG blocks), what may be changed in it, and the order of writes for a change. Tested on the host (test.c).
 *
 * The order of writes is the point. A table is never changed in place: the new PART, FSHD and LSEG blocks go to
 * unused blocks behind the ones in use, then ONE write of block 0 makes them the table. The same again puts them
 * right behind block 0, in the order Media Toolbox expects (RDSK, PART, FSHD, LSEG), and the copy is blanked.
 * After every single block the disk holds a complete, valid table: the old one or the new one, never a mix.
 *
 * No C library: this is compiled into a program without one.
 */
#include <stdint.h>
#include <stddef.h>

enum { BLOCK = 512, RDB_END = 0xffffffffu, PARTS = 24, AREA = 4096 };       /* AREA: blocks of a table looked at */
enum { ID_RDSK = 0x5244534b, ID_PART = 0x50415254, ID_FSHD = 0x46534844, ID_LSEG = 0x4c534547 };
enum { PART_BOOTABLE = 1, PART_NOMOUNT = 2 };
enum { NEW = -1, BACK = -2 };

struct part {
    char name[32];              /* the device, "DH0" */
    uint32_t low, high;         /* cylinders, both in it */
    uint32_t dostype, flags;
    int32_t pri;                /* boot priority */
    int from;                   /* which partition of the table on the disk this is; NEW: made here; BACK: from a
                                   copy of a table, a partition the disk does not have now */
    uint8_t raw[BLOCK];         /* its PART block as read, so that what is not understood is kept */
};

struct table {
    uint32_t cylinders, heads, sectors, cyl_blocks, lo_cyl, hi_cyl;
    uint32_t reserved_hi;       /* the last block the table may use */
    uint32_t high;              /* the last block it uses */
    int count;
    struct part part[PARTS];
    int fs_count, headers;      /* FSHD and LSEG blocks; the first `headers` are FSHD */
    uint16_t fs[AREA];          /* where they are on the disk, in the order they are written */
};

struct gap { uint32_t low, high; };
struct plan { uint32_t n, shadow, clear; };

static uint32_t get(const uint8_t *block, unsigned i)
{
    const uint8_t *p = block + 4 * i;
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static void set(uint8_t *block, unsigned i, uint32_t v)
{
    uint8_t *p = block + 4 * i;
    p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v;
}

static void bytes_copy(uint8_t *to, const uint8_t *from, uint32_t n) { while (n--) *to++ = *from++; }
static void bytes_zero(uint8_t *to, uint32_t n) { while (n--) *to++ = 0; }
static int bytes_same(const uint8_t *a, const uint8_t *b, uint32_t n) { while (n--) if (*a++ != *b++) return 0; return 1; }

/* The sum of a block's longs is 0 */
static int sum_ok(const uint8_t *block)
{
    const uint32_t longs = get(block, 1);
    uint32_t sum = 0;
    if (longs < 6 || longs > BLOCK / 4) return 0;
    for (uint32_t i = 0; i < longs; i++) sum += get(block, i);
    return !sum;
}

static void sum_fix(uint8_t *block)
{
    uint32_t sum = 0;
    set(block, 2, 0);
    for (uint32_t i = 0; i < get(block, 1); i++) sum += get(block, i);
    set(block, 2, 0u - sum);
}

static int upper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

static int name_same(const char *a, const char *b)
{
    while (*a && upper(*a) == upper(*b)) { a++; b++; }
    return upper(*a) == upper(*b);
}

/* A device name AmigaOS and its Shell take without quotes: 1 to 30 of A-Z a-z 0-9 _ - . */
static int name_ok(const char *name)
{
    unsigned n = 0;
    for (; name[n]; n++) {
        const int c = name[n];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
            return 0;
    }
    return n >= 1 && n <= 30;
}

/* The table in `area` (the first `blocks` blocks of the disk). 0 if it is one this program may change, else why not.
   A table which is refused here is shown and left alone. */
static const char *table_read(const uint8_t *area, uint32_t blocks, struct table *t)
{
    uint8_t seen[AREA / 8];
    uint32_t limit, top = 0, next;

    bytes_zero((uint8_t *)t, sizeof(*t));
    if (blocks < 16) return "There is no Amiga partition table on this disk.";
    if (get(area, 0) != ID_RDSK) {
        for (unsigned i = 1; i < 16; i++)
            if (get(area + i * BLOCK, 0) == ID_RDSK && sum_ok(area + i * BLOCK)) return "The partition table is not in the first block of the disk.";
        return "There is no Amiga partition table on this disk.";
    }
    if (!sum_ok(area) || get(area, 1) < 39) return "The partition table is damaged (checksum of block 0).";
    if (get(area, 4) != BLOCK) return "The table is for blocks which are not 512 bytes.";
    if (get(area, 6) != RDB_END || get(area, 9) != RDB_END) return "The table has a bad-block or drive-init list.";
    /* the first reserved long is the list of boot code blocks on other machines; 0 in tables of older card makers */
    if (get(area, 10) != RDB_END && get(area, 10)) return "The table has boot code blocks.";
    t->cylinders = get(area, 16); t->sectors = get(area, 17); t->heads = get(area, 18);
    t->lo_cyl = get(area, 34); t->hi_cyl = get(area, 35); t->cyl_blocks = get(area, 36);
    t->reserved_hi = get(area, 33);
    if (get(area, 32) || !t->heads || !t->sectors || t->heads > 255 || t->sectors > 65535 ||
        t->cyl_blocks != t->heads * t->sectors || t->lo_cyl > t->hi_cyl || t->hi_cyl >= t->cylinders ||
        (uint64_t)t->lo_cyl * t->cyl_blocks <= t->reserved_hi ||
        (uint64_t)t->cylinders * t->cyl_blocks > 0xffffffffu)       /* block numbers are 32 bits here: 2 TiB */
        return "The geometry in the table is not one this program handles.";
    limit = t->reserved_hi < blocks - 1 ? t->reserved_hi : blocks - 1;
    if (limit > AREA - 1) limit = AREA - 1;
    bytes_zero(seen, sizeof(seen));
#define TAKE(number, id) do { \
        if (!(number) || (number) > limit || (seen[(number) / 8] & (1 << ((number) % 8)))) return "The table has a broken chain of blocks."; \
        seen[(number) / 8] |= 1 << ((number) % 8); \
        if (get(area + (number) * BLOCK, 0) != (id) || !sum_ok(area + (number) * BLOCK)) return "The table has a damaged block."; \
        if ((number) > top) top = (number); } while (0)
    for (next = get(area, 7); next != RDB_END; next = get(area + next * BLOCK, 4)) {
        const uint8_t *b = area + next * BLOCK;
        struct part *p = &t->part[t->count];
        TAKE(next, ID_PART);
        if (t->count == PARTS) return "The table has more partitions than this program handles.";
        if (get(b, 1) < 49) return "The table has a damaged block.";           /* the sum covers its values */
        if (b[36] > 30) return "A partition has a name which is too long.";
        for (unsigned i = 0; i < b[36]; i++) p->name[i] = b[37 + i];
        p->flags = get(b, 5); p->low = get(b, 41); p->high = get(b, 42);
        p->pri = (int32_t)get(b, 47); p->dostype = get(b, 48); p->from = t->count;
        if (get(b, 32) < 16 || get(b, 33) != BLOCK / 4 || get(b, 35) != t->heads || get(b, 37) != t->sectors)
            return "A partition has a geometry of its own.";
        if (p->low > p->high || p->low < t->lo_cyl || p->high > t->hi_cyl) return "A partition lies outside the disk.";
        for (int i = 0; i < t->count; i++)
            if (p->low <= t->part[i].high && t->part[i].low <= p->high) return "Two partitions overlap.";
        bytes_copy(p->raw, b, BLOCK);
        t->count++;
    }
    for (next = get(area, 8); next != RDB_END; next = get(area + next * BLOCK, 4)) {
        TAKE(next, ID_FSHD);
        t->fs[t->fs_count++] = next;
    }
    t->headers = t->fs_count;
    for (int h = 0; h < t->headers; h++)
        for (next = get(area + t->fs[h] * BLOCK, 18); next != RDB_END; next = get(area + next * BLOCK, 4)) {
            TAKE(next, ID_LSEG);
            t->fs[t->fs_count++] = next;
        }
#undef TAKE
    if (get(area, 38) != RDB_END && get(area, 38) > top) top = get(area, 38);
    if (top > limit) return "The table uses blocks outside its reserved area.";
    t->high = top;
    return 0;
}

/* The table as changed by the user: 0 if it may be written, else why not */
static const char *table_check(const struct table *t)
{
    for (int i = 0; i < t->count; i++) {
        const struct part *p = &t->part[i];
        if (!name_ok(p->name)) return "A device name has 1 to 30 letters, digits, _ - or . and nothing else.";
        if (p->low > p->high || p->low < t->lo_cyl || p->high > t->hi_cyl) return "A partition lies outside the disk.";
        if (p->pri < -128 || p->pri > 127) return "The boot priority is from -128 to 127.";
        for (int k = 0; k < i; k++) {
            if (name_same(p->name, t->part[k].name)) return "Two partitions have the same device name.";
            if (p->low <= t->part[k].high && t->part[k].low <= p->high) return "Two partitions overlap.";
        }
    }
    return 0;
}

/* The free runs of cylinders, from the start of the disk. How many */
static int table_gaps(const struct table *t, struct gap *gaps, int max)
{
    uint32_t at = t->lo_cyl;
    int n = 0;
    for (;;) {
        const struct part *first = 0;
        for (int i = 0; i < t->count; i++)
            if (t->part[i].high >= at && (!first || t->part[i].low < first->low)) first = &t->part[i];
        const uint32_t end = first ? first->low : t->hi_cyl + 1;
        if (end > at && n < max) { gaps[n].low = at; gaps[n].high = end - 1; n++; }
        if (!first || first->high >= t->hi_cyl) return n;
        at = first->high + 1;
    }
}

static uint32_t cyl_of_mib(const struct table *t, uint32_t mib)
{
    const uint64_t cyls = ((uint64_t)mib * 2048 + t->cyl_blocks - 1) / t->cyl_blocks;      /* not less than asked */
    return cyls ? (cyls > 0xffffffffu ? 0xffffffffu : (uint32_t)cyls) : 1;
}

static uint32_t mib_of_cyl(const struct table *t, uint32_t cyls) { return (uint32_t)((uint64_t)cyls * t->cyl_blocks / 2048); }

/* A new partition of `cyls` cylinders (the whole gap if there are fewer) at the start of a gap. Its number, -1 if
   the table is full */
static int table_add(struct table *t, const struct gap *gap, uint32_t cyls, const char *name, uint32_t dostype)
{
    struct part *p = &t->part[t->count];
    unsigned i = 0;
    if (t->count == PARTS) return -1;
    bytes_zero((uint8_t *)p, sizeof(*p));
    if (cyls > gap->high - gap->low + 1) cyls = gap->high - gap->low + 1;
    for (; name[i] && i < 30; i++) p->name[i] = name[i];
    p->low = gap->low; p->high = gap->low + cyls - 1; p->dostype = dostype; p->from = NEW;
    return t->count++;
}

/* A partition gets `cyls` cylinders from where it starts. 0 if what follows it leaves no room */
static int table_resize(struct table *t, int index, uint32_t cyls)
{
    struct part *p = &t->part[index];
    uint32_t room = t->hi_cyl;
    for (int i = 0; i < t->count; i++)
        if (i != index && t->part[i].low > p->low && t->part[i].low - 1 < room) room = t->part[i].low - 1;
    if (!cyls || cyls - 1 > room - p->low) return 0;
    p->high = p->low + cyls - 1;
    return 1;
}

static void table_delete(struct table *t, int index)
{
    for (int i = index; i + 1 < t->count; i++) t->part[i] = t->part[i + 1];
    t->count--;
}

/* Whether the files of a partition survive the change: it is on the disk already, at the same place, of the same
   size and for the same file system */
static int part_kept(const struct table *disk, const struct part *p)
{
    return p->from >= 0 && p->low == disk->part[p->from].low && p->high == disk->part[p->from].high &&
           p->dostype == disk->part[p->from].dostype;
}

/* A partition the machine starts from (number `index` on the disk) is in `want` as it is on the disk: place, size,
   file system, name, flags and priority. The firmware of AmiPi Direct reads the kernel from the one named DH0. */
static int table_keeps(const struct table *disk, const struct table *want, int index)
{
    const struct part *old = &disk->part[index];
    for (int i = 0; i < want->count; i++) {
        const struct part *p = &want->part[i];
        if (p->from == index)
            return part_kept(disk, p) && name_same(p->name, old->name) && p->flags == old->flags && p->pri == old->pri;
    }
    return 0;
}

/* The table of a copy (`saved`, read with table_read) as a change of the disk's table: partitions the disk has at
   the same place are the disk's own, the others come BACK. 0 if the copy is of another disk */
static int table_restore(const struct table *disk, const struct table *saved, struct table *want)
{
    if (saved->cylinders != disk->cylinders || saved->heads != disk->heads || saved->sectors != disk->sectors ||
        saved->lo_cyl != disk->lo_cyl || saved->hi_cyl != disk->hi_cyl) return 0;
    *want = *disk;
    want->count = saved->count;
    for (int i = 0; i < saved->count; i++) {
        struct part *p = &want->part[i];
        *p = saved->part[i];
        p->from = BACK;
        for (int k = 0; k < disk->count; k++)
            if (disk->part[k].low == p->low && disk->part[k].high == p->high && disk->part[k].dostype == p->dostype) {
                p->from = k;                            /* its block stays the disk's: only name, flags and priority come back */
                bytes_copy(p->raw, disk->part[k].raw, BLOCK);
            }
    }
    return 1;
}

/* The first name of DH0, DH1... which no partition of the table has and `taken` (may be 0) does not refuse */
static void name_free(const struct table *t, int (*taken)(void *, const char *), void *context, char *to)
{
    for (int n = 0; n < 100; n++) {
        int used = 0;
        to[0] = 'D'; to[1] = 'H';
        if (n < 10) { to[2] = '0' + n; to[3] = 0; } else { to[2] = '0' + n / 10; to[3] = '0' + n % 10; to[4] = 0; }
        for (int i = 0; i < t->count; i++) used |= name_same(t->part[i].name, to);
        if (!used && !(taken && taken(context, to))) return;
    }
}

/* Block 0 of a table for a disk without one: cylinders of 1 MiB (16 heads of 128 sectors), the first two for the
   table. 0 if the disk is too small */
static int table_new(uint8_t *root, uint32_t disk_blocks)
{
    const uint32_t heads = 16, sectors = 128, cylinders = disk_blocks / (heads * sectors);
    static const char names[] = "AmiPi   Direct disk     1.0 ";
    if (cylinders < 4) return 0;
    bytes_zero(root, BLOCK);
    set(root, 0, ID_RDSK); set(root, 1, 64); set(root, 3, 7); set(root, 4, BLOCK);
    set(root, 5, 0x12);                                 /* the last unit of its address; the names below are valid */
    for (unsigned i = 6; i < 16; i++) set(root, i, RDB_END);
    set(root, 16, cylinders); set(root, 17, sectors); set(root, 18, heads); set(root, 19, 1); set(root, 20, cylinders);
    set(root, 24, cylinders); set(root, 25, cylinders); set(root, 26, 3);
    set(root, 32, 0); set(root, 33, 2 * heads * sectors - 1); set(root, 34, 2); set(root, 35, cylinders - 1);
    set(root, 36, heads * sectors); set(root, 38, 0);
    for (unsigned i = 0; i < 28; i++) root[160 + i] = names[i];
    sum_fix(root);
    return 1;
}

/* The PART, FSHD and LSEG blocks of `want` into `image` from block `base` on, and block 0 pointing at them.
   The file system blocks come from `now`, where `disk` says they are. */
static void emit(uint8_t *image, uint32_t base, const uint8_t *now, const struct table *disk, const struct table *want)
{
    const uint32_t fs_base = base + want->count, n = want->count + disk->fs_count;

    for (int i = 0; i < want->count; i++) {
        const struct part *p = &want->part[i];
        uint8_t *b = image + (base + i) * BLOCK;
        unsigned length = 0;
        bytes_copy(b, p->raw, BLOCK);
        if (p->from == NEW) {                           /* what the first partition of the disk has */
            static const uint32_t usual[4] = { 80, 0, 0x7fffffff, 0xfffffffe };
            set(b, 32, 16); set(b, 36, 1); set(b, 38, 2);
            for (unsigned k = 0; k < 4; k++) set(b, 43 + k, disk->count ? get(disk->part[0].raw, 43 + k) : usual[k]);
        }
        set(b, 0, ID_PART); set(b, 1, 64); set(b, 3, 7);
        set(b, 4, i + 1 < want->count ? base + i + 1 : RDB_END);
        set(b, 5, p->flags);
        bytes_zero(b + 36, 32);
        while (p->name[length] && length < 30) { b[37 + length] = p->name[length]; length++; }
        b[36] = length;
        set(b, 33, BLOCK / 4); set(b, 35, want->heads); set(b, 37, want->sectors);
        set(b, 41, p->low); set(b, 42, p->high); set(b, 47, (uint32_t)p->pri); set(b, 48, p->dostype);
        sum_fix(b);
    }
    for (int i = 0; i < disk->fs_count; i++) {
        uint8_t *b = image + (fs_base + i) * BLOCK;
        const unsigned links[2] = { 4, 18 };            /* the next block; of an FSHD also its first LSEG */
        bytes_copy(b, now + disk->fs[i] * BLOCK, BLOCK);
        for (int k = 0; k < (i < disk->headers ? 2 : 1); k++) {
            const uint32_t old = get(b, links[k]);
            for (int j = 0; old != RDB_END && j < disk->fs_count; j++)
                if (disk->fs[j] == old) { set(b, links[k], fs_base + j); break; }
        }
        sum_fix(b);
    }
    bytes_copy(image, now, BLOCK);
    set(image, 7, want->count ? base : RDB_END);
    set(image, 8, disk->fs_count ? fs_base : RDB_END);
    set(image, 38, n ? base + n - 1 : 0);
    sum_fix(image);
}

/* The two pictures of the table's area for a change from `disk` (read from `now`) to `want`: `a` with the new
   blocks behind the old ones, `b` as the area is in the end. 0, or why the change cannot be made safely.
   now, a and b are AREA blocks each. */
static const char *table_images(const uint8_t *now, const struct table *disk, const struct table *want,
                                uint8_t *a, uint8_t *b, struct plan *p)
{
    const uint32_t limit = disk->reserved_hi < AREA - 1 ? disk->reserved_hi : AREA - 1;
    const char *why = table_check(want);

    if (why) return why;
    p->n = want->count + disk->fs_count;
    p->shadow = disk->high + 1 > p->n + 1 ? disk->high + 1 : p->n + 1;
    if (p->n && p->shadow + p->n - 1 > limit) return "The table's reserved area has no room for a safe change.";
    p->clear = p->n && p->shadow + p->n - 1 > disk->high ? p->shadow + p->n - 1 : disk->high;
    bytes_copy(a, now, AREA * BLOCK);
    bytes_copy(b, now, AREA * BLOCK);
    emit(a, p->shadow, now, disk, want);
    emit(b, 1, now, disk, want);
    for (uint32_t i = p->n + 1; i <= p->clear; i++) bytes_zero(b + i * BLOCK, BLOCK);
    return 0;
}

/* Write number i of a change: which block, and from which picture (0: a, 1: b). 0 when there is no such write.
   The old table is in force until write number p->n is on the disk, the new one from then on. */
static int plan_step(const struct plan *p, uint32_t i, uint32_t *block, int *image)
{
    if (i <= p->n) { *block = i < p->n ? p->shadow + i : 0; *image = 0; return 1; }
    i -= p->n + 1;
    if (i <= p->n) { *block = i < p->n ? 1 + i : 0; *image = 1; return 1; }
    i -= p->n + 1;
    *block = p->n + 1 + i; *image = 1;
    return *block <= p->clear;
}

/* ---- texts ---- */

static const struct { uint32_t type; const char *name; } systems[] = {
    { 0x444f5307, "FFS, long names" }, { 0x53465300, "SFS" }, { 0x53465302, "SFS for large files" } };
enum { SYSTEMS = 3 };

static char *text(char *to, char *end, const char *from)
{
    while (*from && to < end) *to++ = *from++;
    *to = 0;
    return to;
}

static char *text_number(char *to, char *end, uint32_t v)
{
    char digits[11]; int i = 10;
    digits[i] = 0;
    do { digits[--i] = '0' + v % 10; v /= 10; } while (v);
    return text(to, end, digits + i);
}

/* "FFS, long names", or the four characters of a type this program has no name for ("DOS\3") */
static void dostype_text(char *to, char *end, uint32_t type)
{
    for (int i = 0; i < SYSTEMS; i++) if (systems[i].type == type) { text(to, end, systems[i].name); return; }
    for (int i = 3; i >= 0 && to + 2 < end; i--) {
        const unsigned c = (type >> (8 * i)) & 255;
        if (c >= 32 && c < 127) *to++ = c; else { *to++ = '\\'; to = text_number(to, end, c); }
    }
    *to = 0;
}

/* "512 KB", "126 MB", "3.9 GB" */
static void size_text(char *to, char *end, uint64_t bytes)
{
    static const char *const units[] = { " KB", " MB", " GB", " TB" };
    uint64_t tenths = bytes * 10 / 1024;
    int unit = 0;
    while (tenths >= 10240 && unit < 3) { tenths /= 1024; unit++; }
    to = text_number(to, end, (uint32_t)(tenths / 10));
    if (unit >= 2 && tenths < 1000) { to = text(to, end, "."); to = text_number(to, end, (uint32_t)(tenths % 10)); }
    text(to, end, units[unit]);
}

/* ---- the AmigaOS 4.1 CD as a file: where a file of it is ---- */

struct iso_entry { uint32_t extent, size; int dir; char name[64]; };
typedef int (*iso_read)(void *context, uint32_t sector, uint8_t *to);       /* 2048 bytes; 0 if it cannot */

static uint32_t le32(const uint8_t *p) { return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

static int iso_root(iso_read read, void *context, struct iso_entry *root)
{
    uint8_t s[2048];
    if (!read(context, 16, s) || s[0] != 1 || !bytes_same(s + 1, (const uint8_t *)"CD001", 5) || s[128] != 0 || s[129] != 8) return 0;
    root->extent = le32(s + 158); root->size = le32(s + 166); root->dir = 1; root->name[0] = 0;
    return 1;
}

/* The entry of a directory at *offset, which moves past it. 1, 0 at the end, -1 if the directory is not sound.
   The names are taken as they are in the primary directory: the AmigaOS CD has its long names there. */
static int iso_next(iso_read read, void *context, const struct iso_entry *dir, uint32_t *offset, struct iso_entry *out)
{
    uint8_t s[2048];
    while (*offset < dir->size) {
        const uint32_t at = *offset % 2048;
        const uint8_t *r = s + at;
        unsigned n;
        if (dir->size > (64u << 20) || !read(context, dir->extent + *offset / 2048, s)) return -1;
        if (!r[0]) { *offset += 2048 - at; continue; }                  /* the rest of the sector is empty */
        if (r[0] < 34 || at + r[0] > 2048 || 33u + r[32] > r[0]) return -1;
        *offset += r[0];
        if (r[32] == 1 && r[33] < 2) continue;                          /* the directory itself and its parent */
        if (r[25] & 0x80) return -1;                                    /* a file in several pieces */
        out->extent = le32(r + 2); out->size = le32(r + 10); out->dir = (r[25] & 2) != 0;
        for (n = 0; n < r[32] && n < 63 && r[33 + n] != ';'; n++) out->name[n] = r[33 + n];
        out->name[n] = 0;
        return 1;
    }
    return 0;
}

/* "Installation-Files/Extras/DiskImage/Devs/diskimage.device" from the root. 1 if it is there */
static int iso_find(iso_read read, void *context, const char *path, struct iso_entry *out)
{
    struct iso_entry dir, e;
    if (!iso_root(read, context, &dir)) return 0;
    while (*path) {
        char name[64];
        uint32_t offset = 0;
        unsigned n = 0;
        int found = 0, got;
        while (*path && *path != '/' && n < 63) name[n++] = *path++;
        name[n] = 0;
        if (*path == '/') path++;
        if (!dir.dir) return 0;
        while ((got = iso_next(read, context, &dir, &offset, &e)) == 1)
            if (name_same(e.name, name)) { found = 1; break; }
        if (!found) return 0;
        dir = e;
    }
    *out = dir;
    return 1;
}

/* ---- what the program asks of the firmware of AmiPi Direct (README.txt), long registers of the monitor port ---- */

enum { DM_CAPS = 40, DM_FREE = 41, DM_COMMAND = 42, DM_STATUS = 43 };
enum { DM_GATE = 1, DM_EXTEND = 2 };                                    /* bits of DM_CAPS */
enum { DM_BEGIN = 1, DM_END = 2, DM_ABORT = 3, DM_NEW_DISK = 4 };       /* commands */
enum { DM_OK = 0, DM_BUSY = 1 };                                        /* DM_STATUS; anything else: refused */

/* The bits of a capability register, 0 if the firmware does not have this interface ("DM", version 1) */
static uint32_t dm_caps(uint32_t reg) { return (reg & 0xffffff00u) == 0x444d0100u ? reg & 0xff : 0; }
static uint32_t dm_command(unsigned code, unsigned unit) { return 0x444d0000u | (code << 8) | (unit & 255); }
