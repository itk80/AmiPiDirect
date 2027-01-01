/*
    Copyright © 2026 itk80

    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

#include <stdint.h>
#include "include/core_affinity.h"
#include "config.h"
#include "support.h"
#include "mmu.h"
#include "host_attrs.h"
#include "tlsf.h"
#include "user_host.h"
#include "user_session.h"
#include "user_play.h"
#include "user_saves.h"
#include "user_pages.h"
#undef USER_HOST_AT
#undef USER_ZONE_AT
#ifdef CM4_MESA
#define USER_HOST_AT 0x00600000ull /* low mailbox below 6 MiB */
#else
#define USER_HOST_AT 0x00400000ull
#endif
#define USER_ZONE_AT 0x7c000000ull
#ifdef BCM2712
#include "ppc_platform.h"
#endif

#if USER_HOST

/*
    One program at user level (EL0) with little-endian data under the big-endian firmware: the byte order of EL0 is
    a bit of its own in SCTLR_EL1, apart from the one of the firmware. The program is an ELF as built for Linux;
    its system calls arrive at the vector of the lower level and are answered here.

    What the firmware is given is either that ELF alone (static) or a tar archive: the program is its file "init",
    the rest are the files the program sees, read-only, at the paths they have in the archive. With an archive the
    program may be dynamic: its interpreter (ld.so) and libraries are loaded from the archive as on Linux.

    The program owns one block of memory (given by the caller, a multiple of 2 MiB in place and size), mapped at the
    address its kind is linked at. Inside a system call the firmware runs on its own tree again (its devices are
    mapped there) and reaches the program's memory through the firmware's view of that block.

    Programs are kept by kind (user_host.h), each with a block and a translation tree of its own; the block's size
    belongs to the program, so every limit below (image, heap, mmap, stack, the program's addresses) is that
    program's. One of them runs at a time.

    Limit: one program at a time, one thread, no interrupts while it runs (so it is stopped, and the core's other
    work is done, only inside its system calls), the block is all the memory it gets and mmap does not take memory
    back.

    Memory on demand (user_pages.h, W3g): a program kept that way has its block as address space only, and a pool
    of memory smaller than the block. A unit of 64 KiB leaves the pool when the program first touches it (its abort
    comes here) or when the firmware does (at() below), cleared then, and goes back when the run is over. The
    firmware reaches such a block through the view the platform keeps for it, in one piece like the block itself.
*/

#define USER_BASE   0x00400000ull
#define USER_SIZE   (user.size)        /* of the program that runs */
#define USER_STACK  0x800000ull     /* the last 8 MiB of the block, as much as Linux gives by default */
#define PHYS_VIEW   0xffffff9000000000ull   /* where the firmware sees all physical memory */
#define USER_ASID   0x20            /* and one more for each kind of program; the PPC core has 1 to 4 */
#if PI5_WATCH_HOST && !PI5_V3D
/* The console over the network asks the firmware's own GPU driver for these two; a build with the host has none */
void pi5_watch_comp(uint32_t *out) { for (int i = 0; i < 7; i++) out[i] = 0; }
unsigned pi5_watch_gpu(void) { return 0; }
#endif
#define FILES       1024    /* the archive's files and those made in the run */
#define WRITTEN_MB  16      /* most that files written in a run may take of the program's block */
#define SPACE_MB    512     /* most address space of a program with memory on demand */
#define PARTS       16      /* most pieces of the image that are loaded as they are touched; more are copied at once */
#define FDS         32
#define PATH        256
#define BUFFERS     4096

/* Memory the program shares with the PPC: the device node 240:0 of the archive looks like a file of this size, and
   mapping it gives this piece of physical memory, where the PPC side expects it.
   Limit: a trial with a fixed place; the board model will hand the place to both sides. */
#ifndef USER_SHARED_AT
#define USER_SHARED_AT  0x02000000ull
#endif
#define USER_SHARED_SIZE 0x200000ull
#define SHARED_DEVICE   (240 << 8)
#define ZONE_SIZE   ((uint64_t)USER_BO_MB << 20)
#define ZONE_BASE   (USER_BASE + USER_SIZE + USER_SHARED_SIZE)   /* where the program sees the zone */
#define ZONE_FIRST  0x600000ull     /* the zone starts with the GPU's page table (4 MiB) and its spare page */

#define EPERM       1
#define ENOENT      2
#define EIO         5
#define EBADF       9
#define EAGAIN      11
#define ENOMEM      12
#define EFAULT      14
#define EEXIST      17
#define ENOTDIR     20
#define EISDIR      21
#define ENOSPC      28
#define ENOTEMPTY   39
#define EINVAL      22
#define EMFILE      24
#define ENOTTY      25
#define ENOSYS      38
#define ENOMEM_CODE (-ENOMEM)   /* the exit code of a run whose pool gave out */
#define ENODEV      19
#define ETIME       62

volatile uint32_t user_host_mark;    /* diagnostics: the count of system calls << 12 | the number of the last one */
volatile uint32_t user_host_stage;   /* diagnostics: 0 the program runs, 1 in a system call, 2 the core's other work,
                                        3 waiting for the binner, 4 waiting for a picture, 5 a picture to the screen */
int (*user_host_tick)(void);        /* if set, called on every system call: the other duties of this core; not 0: the program has to end */
void (*user_host_irq)(void);        /* set by a platform that passes interrupts of the lower level to user_host_interrupt(): programs run
                                       with IRQs on, and this is called at each: the source dealt with, and short work only */
uint64_t user_save[18];             /* x19..x30, the stack and the state of the firmware when it entered the program, x12, x18, FPCR, FPSR */
uint64_t user_save_vectors[48];     /* q8..q31: the firmware keeps registers of its guests in some of them */
int user_enter(uint64_t entry, uint64_t stack, uint64_t state);     /* state: SPSR of the program, interrupts on or off */
void user_back(void);

__asm__(
"       .text\n"
"       .globl user_enter\n"
"user_enter:\n"
"       adrp x9, user_save\n"
"       add x9, x9, :lo12:user_save\n"
"       stp x19, x20, [x9]\n"
"       stp x21, x22, [x9, #16]\n"
"       stp x23, x24, [x9, #32]\n"
"       stp x25, x26, [x9, #48]\n"
"       stp x27, x28, [x9, #64]\n"
"       stp x29, x30, [x9, #80]\n"
"       stp x12, x18, [x9, #112]\n"
"       mov x10, sp\n"
"       mrs x11, DAIF\n"
"       mrs x12, CurrentEL\n"
"       orr x11, x11, x12\n"
"       mrs x12, SPSel\n"
"       orr x11, x11, x12\n"            /* what SPSR must hold to come back to exactly this state */
"       stp x10, x11, [x9, #96]\n"
"       mrs x10, FPCR\n"
"       mrs x11, FPSR\n"
"       stp x10, x11, [x9, #128]\n"
"       adrp x10, user_save_vectors\n"
"       add x10, x10, :lo12:user_save_vectors\n"
"       stp q8, q9, [x10, #0]\n"
"       stp q10, q11, [x10, #32]\n"
"       stp q12, q13, [x10, #64]\n"
"       stp q14, q15, [x10, #96]\n"
"       stp q16, q17, [x10, #128]\n"
"       stp q18, q19, [x10, #160]\n"
"       stp q20, q21, [x10, #192]\n"
"       stp q22, q23, [x10, #224]\n"
"       stp q24, q25, [x10, #256]\n"
"       stp q26, q27, [x10, #288]\n"
"       stp q28, q29, [x10, #320]\n"
"       stp q30, q31, [x10, #352]\n"
"       msr ELR_EL1, x0\n"
"       msr SPSR_EL1, x2\n"             /* EL0, interrupts masked or not */
"       tbz x12, #0, 1f\n"
"       msr SP_EL0, x1\n"
"       b 2f\n"
"1:     mov sp, x1\n"                   /* the firmware itself was on SP_EL0 */
"2:     mov x0, #0\n"
"       mov x1, #0\n"
"       mov x2, #0\n"
"       mov x29, #0\n"
"       mov x30, #0\n"
"       eret\n"
"       .globl user_back\n"
"user_back:\n"                          /* the exit system call returns here, at the firmware's level, x0 is the code */
"       adrp x9, user_save\n"
"       add x9, x9, :lo12:user_save\n"
"       ldp x19, x20, [x9]\n"
"       ldp x21, x22, [x9, #16]\n"
"       ldp x23, x24, [x9, #32]\n"
"       ldp x25, x26, [x9, #48]\n"
"       ldp x27, x28, [x9, #64]\n"
"       ldp x29, x30, [x9, #80]\n"
"       ldp x12, x18, [x9, #112]\n"
"       ldp x10, x11, [x9, #128]\n"
"       msr FPCR, x10\n"
"       msr FPSR, x11\n"
"       adrp x10, user_save_vectors\n"
"       add x10, x10, :lo12:user_save_vectors\n"
"       ldp q8, q9, [x10, #0]\n"
"       ldp q10, q11, [x10, #32]\n"
"       ldp q12, q13, [x10, #64]\n"
"       ldp q14, q15, [x10, #96]\n"
"       ldp q16, q17, [x10, #128]\n"
"       ldp q18, q19, [x10, #160]\n"
"       ldp q20, q21, [x10, #192]\n"
"       ldp q22, q23, [x10, #224]\n"
"       ldp q24, q25, [x10, #256]\n"
"       ldp q26, q27, [x10, #288]\n"
"       ldp q28, q29, [x10, #320]\n"
"       ldp q30, q31, [x10, #352]\n"
"       ldr x10, [x9, #96]\n"
"       mov sp, x10\n"
"       ret\n"
);

/* A file of the archive, or one made in this run. Names have no slash in front; the root is the empty name.
   The archive's bytes are never changed: a file that is written gets bytes of its own in the program's block. */
struct file {
    const char *name, *link;        /* link: where a symbolic link points */
    const uint8_t *data;
    uint64_t size;
    uint64_t room;                  /* bytes it has at data, of the program's block; 0: data is the archive's */
    const uint8_t *kept;            /* while it is open for writing: as it was when it was opened, */
    uint64_t kept_size;             /* NOT_THERE if it was made by that opening */
    uint32_t device;                /* of a device node: major << 8 | minor */
    uint16_t writers;               /* descriptors it is open for writing with */
    char type;                      /* as in tar: '0' file, '2' link, '3' device, '5' directory; 0: removed */
};
#define NOT_THERE (~0ull)

static struct {
    uint8_t *mem;               /* the program's block as the firmware sees it */
    uint64_t size;              /* of the block */
    int gpu;                    /* the program has the V3D device and its zone */
    int reason;                 /* why the run did not start or how it was cut short: USER_OK.. of user_host.h */
    uint64_t ttbr, shared;      /* the program's tree, the firmware's tree */
    uint64_t brk, brk_min, brk_most;    /* the heap grows up from the end of the image */
    uint64_t map;               /* mmap hands out memory downwards from below the stack */
    int state;                  /* 0 none, 1 running, 2 leaving */
    int code;
    struct file file[FILES];
    int files;
    struct { int file; uint64_t at; int mode; } fd[FDS];    /* file: index + 1, 0 free; the first three are the console;
                                                               mode: 1, 2 for writing (as open's), 4 writes go to the end */
    uint64_t written;           /* bytes of the block taken for written files */
    int saves, saves_changed, saves_off;    /* the directory kept between runs (0 none); something in it changed;
                                               its import failed: nothing is exported */
    char names[FILES * 64];     /* never given back in a run */
    unsigned names_used;
    struct { uint64_t address, size; uint32_t gpu, job; uint8_t free; } buffer[BUFFERS];    /* of the V3D device; a handle is the index + 1; job: the last one that used it */
    uint64_t zone, zone_used;   /* the buffers' zone: its physical address, how much of it was handed out */
    uint64_t core;              /* the core the program runs on */
    unsigned buffers, syncs, submits, traced;
    unsigned shown;             /* pictures put on the screen, and the timer's ticks that took */
    uint64_t shown_ticks;
    uint64_t tick_due;          /* when the core's other work is done next */
    uint64_t left, gap;         /* when the program was last given the processor, and the longest it kept it */
    uint64_t interrupts;        /* that found it running */
    uint64_t clear_ticks;       /* the timer's ticks clearing the block took */
    uint64_t calls, tick_ticks, bin_ticks, wait_ticks;  /* system calls; ticks in the core's other work, in the binner, waiting for pictures */
    int ring_mapped;            /* the memory shared with the PPC is in the program's tree */
    /* Memory on demand. unit: for each unit of the block, the pool's unit it has + 1, 0 none. Units leave the pool
       in the pool's order and come back together. */
    uint64_t pool;              /* where the pool is; 0: the block is one piece of memory */
    uint32_t units, units_used, units_most;     /* the pool's units, how many are out, the most there were */
    uint32_t faults, units_own;                 /* aborts of the program answered with a unit; units the firmware's own accesses took */
    uint64_t paged;             /* bytes of the block that may have units in the tree and the view */
    /* Pieces of the image (the archive's bytes) that come into a unit when it leaves the pool, not before */
    struct { uint64_t address, size; const uint8_t *from; } part[PARTS];
    int parts;
    uint16_t unit[SPACE_MB << 4];
} user;

static int has_slash(const char *p) { while (*p && *p != '/') p++; return *p; }
static int same(const void *a, const void *b, int n) { const uint8_t *x = a, *y = b; while (n-- && *x == *y) x++, y++; return n < 0; }
static uint64_t le(const uint8_t *p, int n) { uint64_t v = 0; while (n--) v = (v << 8) | p[n]; return v; }
static void put_le(uint8_t *p, uint64_t v, int n) { for (int i = 0; i < n; i++, v >>= 8) p[i] = v; }

static void leave(int code);

/* Are length bytes at address the program's: nothing is touched */
static int inside(uint64_t address, uint64_t length)
{
    return address >= USER_BASE && length <= USER_SIZE && address - USER_BASE <= USER_SIZE - length;
}

/* What the image has for the block's unit goes to where the firmware sees that unit (NULL: nowhere, only asked);
   0 if it has nothing */
static int parts_to(uint64_t unit, uint8_t *to)
{
    const uint64_t first = USER_BASE + unit * USER_UNIT, end = first + USER_UNIT;
    int some = 0;

    for (int i = 0; i < user.parts; i++) {
        const uint64_t from = user.part[i].address > first ? user.part[i].address : first;
        const uint64_t until = user.part[i].address + user.part[i].size < end ? user.part[i].address + user.part[i].size : end;

        if (from < until) {
            if (to)
                memcpy(to + (from - first), user.part[i].from + (from - user.part[i].address), until - from);
            some = 1;
        }
    }
    return some;
}

/* Memory on demand: a unit of the pool for the block's unit, cleared, with what the image has there, in the
   program's tree and in the view. 0 if the pool or the tables gave out: a program that runs is ended then, as a
   stopped one is. */
static int unit_new(uint64_t unit)
{
    const uint64_t memory = user.pool + user.units_used * USER_UNIT;
    uint64_t before, after;

    if (user.units_used == user.units || !user_pages_show) {
        if (user.reason != USER_NO_MEMORY)
            kprintf("[USER] the pool of %d units is used up\n", (int)user.units);
        user.reason = USER_NO_MEMORY;
    }
    else {
        __asm__ volatile("mrs %0, CNTPCT_EL0":"=r"(before));
        bzero((void *)(PHYS_VIEW + memory), USER_UNIT);
        if (parts_to(unit, (uint8_t *)(PHYS_VIEW + memory))) {
            /* code may have come in, written through the firmware's own view of the memory, and what the
               processor holds of this memory as instructions may be an earlier program's */
            arm_flush_cache(PHYS_VIEW + memory, USER_UNIT);
            __asm__ volatile("ic ialluis; isb");
        }
        __asm__ volatile("mrs %0, CNTPCT_EL0":"=r"(after));
        user.clear_ticks += after - before;
        if (user_pages_show(user.ttbr, USER_BASE + unit * USER_UNIT, user.mem + unit * USER_UNIT, memory) < 0) {
            kprintf("[USER] no translation tables for a unit of the program\n");
            user.reason = USER_NO_TABLES;
        }
        else {
            user.unit[unit] = ++user.units_used;
            if (user.units_used > user.units_most)
                user.units_most = user.units_used;
            return 1;
        }
    }
    if (user.state == 1)
        leave(user.reason == USER_NO_MEMORY ? ENOMEM_CODE : -1);
    return 0;
}

/* The run's units are back in the pool: nothing of the block is in the tree or in the view */
static void units_back(void)
{
    if (user.paged) {
        user_pages_hide(user.ttbr, USER_BASE, user.mem, user.paged);
        memset(user.unit, 0, sizeof(user.unit));
        user.units_used = 0;
        user.paged = 0;
    }
}

/* The firmware's pointer to length bytes of the program at address, NULL if any of them is not the program's (or,
   with memory on demand, has no memory yet and gets none) */
static uint8_t *at(uint64_t address, uint64_t length)
{
    if (!inside(address, length))
        return NULL;
    if (user.pool && length)
        for (uint64_t unit = (address - USER_BASE) / USER_UNIT; unit <= (address - USER_BASE + length - 1) / USER_UNIT; unit++)
            if (!user.unit[unit]) {
                if (!unit_new(unit))
                    return NULL;
                user.units_own++;
            }
    return user.mem + (address - USER_BASE);
}

/* Zeros in length bytes of the program at address; memory on demand that nobody touched yet is zero when it comes */
static void clear(uint64_t address, uint64_t length)
{
    if (!user.pool) {
        bzero(user.mem + (address - USER_BASE), length);
        return;
    }
    for (uint64_t end = address + length, next; address < end; address = next) {
        const uint64_t unit = (address - USER_BASE) / USER_UNIT;

        next = (address | (USER_UNIT - 1)) + 1;
        if (next > end)
            next = end;
        /* a unit that is there, or one the image would fill when it comes (it comes now) */
        if (user.unit[unit] || (parts_to(unit, NULL) && at(address, 1)))
            bzero(user.mem + (address - USER_BASE), next - address);
    }
}

/* What the firmware wrote of the block through its view is in memory for the program */
static void flush_block(void)
{
    if (!user.pool)
        arm_flush_cache((uintptr_t)user.mem, USER_SIZE);
    else
        for (uint64_t unit = 0; unit < USER_SIZE / USER_UNIT; unit++)
            if (user.unit[unit])
                arm_flush_cache((uintptr_t)user.mem + unit * USER_UNIT, USER_UNIT);
    __asm__ volatile("ic ialluis; isb");    /* and nothing an earlier program had at this memory is taken for its instructions */
}

/* A text of the program, NULL if it does not end inside the program within PATH bytes */
static const char *text_at(uint64_t address)
{
    for (uint64_t n = 0; n < PATH; n++) {
        const uint8_t *c = at(address + n, 1);

        if (!c)
            return NULL;
        if (!*c)
            return (const char *)at(address, 1);
    }
    return NULL;
}

/* ---- files ---- */

/* in, taken from the directory dir (a name of the table) unless it starts with a slash, as a name of the table:
   no slash in front or at the end, no empty, "." or ".." parts. 0 if it does not fit. */
static int name_of(const char *dir, const char *in, char *out)
{
    int n = 0;

    for (int pass = *in == '/'; pass < 2; pass++) {
        const char *p = pass ? in : dir;

        while (*p) {
            int length = 0;

            while (*p == '/') p++;
            while (p[length] && p[length] != '/') length++;
            if (length == 2 && p[0] == '.' && p[1] == '.') {
                while (n > 0 && out[--n] != '/') ;
            }
            else if (length && !(length == 1 && p[0] == '.')) {
                if (n + length + 2 > PATH)
                    return 0;
                if (n) out[n++] = '/';
                memcpy(out + n, p, length);
                n += length;
            }
            p += length;
        }
    }
    out[n] = 0;
    return 1;
}

static int lookup(const char *name, int length)
{
    for (int i = 0; i < user.files; i++) {
        if (user.file[i].type && (int)strlen(user.file[i].name) == length && same(user.file[i].name, name, length))
            return i;
    }
    return -1;
}

/* Index of the file a path names, -1 if there is none. Every directory on the way has to be in the table. Links on
   the way are followed, one in the last place only when follow is set. Limit: eight links in all. */
static int find(const char *dir, const char *path, int follow)
{
    char name[PATH], target[PATH], rest[PATH];
    int links = 0;

    if (!name_of(dir, path, name))
        return -1;
    for (int start = 0, end = 0; ; ) {
        const int length = strlen(name);
        int file;

        while (end < length && name[end] != '/') end++;
        file = lookup(name, end);
        if (file < 0)
            return -1;
        if (user.file[file].type == '2' && (end < length || follow)) {
            /* the link's target, taken from the directory the link is in, then the rest of the path */
            if (++links > 8)
                return -1;
            memcpy(rest, name + end, length - end + 1);
            name[start ? start - 1 : 0] = 0;
            if (!name_of(name, user.file[file].link, target) || !name_of(target, rest + (rest[0] == '/'), name))
                return -1;
            start = end = 0;
            continue;
        }
        if (end == length)
            return file;
        start = ++end;
    }
}

static const char *keep(const char *a, int na, const char *b, int nb)
{
    char *out = user.names + user.names_used;

    if (user.names_used + na + nb + 2 > sizeof(user.names))
        return NULL;
    memcpy(out, a, na);
    if (na && nb) out[na++] = '/';
    memcpy(out + na, b, nb);
    out[na + nb] = 0;
    user.names_used += na + nb + 1;
    return out;
}

static int length_to(const uint8_t *p, int max) { int n = 0; while (n < max && p[n]) n++; return n; }
static uint64_t octal(const uint8_t *p, int n) { uint64_t v = 0; while (n-- && *p >= '0' && *p <= '7') v = v * 8 + *p++ - '0'; return v; }

/* The table of files from a tar archive (ustar). 0 if it is not one or does not fit. */
static int archive(const uint8_t *tar, uint64_t size)
{
    char name[PATH];

    user.files = 1;
    user.file[0] = (struct file){ .name = "", .type = '5' };
    for (uint64_t at = 0; at + 512 <= size && tar[at]; ) {
        const uint8_t *h = tar + at;
        const uint64_t length = octal(h + 124, 11);
        struct file *f = &user.file[user.files];
        const char *full;

        if (!same(h + 257, "ustar", 5) || length > size - at - 512 || user.files == FILES)
            return 0;
        full = keep((const char *)h + 345, length_to(h + 345, 155), (const char *)h, length_to(h, 100));
        if (!full || !name_of("", full, name))
            return 0;
        memcpy((char *)full, name, strlen(name) + 1);       /* the normal form is never longer */
        *f = (struct file){ .name = full, .data = h + 512, .size = length, .type = h[156] ? h[156] : '0',
                            .device = octal(h + 329, 7) << 8 | octal(h + 337, 7) };
        if (f->type == '2' && !(f->link = keep("", 0, (const char *)h + 157, length_to(h + 157, 100))))
            return 0;
        if (name[0] && (f->type == '0' || f->type == '2' || f->type == '3' || f->type == '5'))
            user.files++;
        at += 512 + ((length + 511) & ~511ull);
    }
    return user.files > 1;
}

static int is_elf(const uint8_t *e, uint64_t size)
{
    return size >= 64 && e[0] == 0x7f && e[1] == 'E' && e[2] == 'L' && e[3] == 'F' && e[4] == 2 && e[5] == 1 &&
           (le(e + 16, 2) == 2 || le(e + 16, 2) == 3) && le(e + 18, 2) == 183;     /* 64-bit, little-endian, AArch64 */
}

int user_host_is_program(const void *image, uintptr_t size)
{
    const uint8_t *e = image;

    /* a static program, an archive, or an archive packed with gzip (deflate) */
    return is_elf(e, size) || (size >= 1024 && (same(e + 257, "ustar", 5) || same(e, "\x1f\x8b\x08", 3)));
}

/* A file of the archive by name and its length, NULL if what was given is no archive or has no such file */
const void *user_host_file(const void *image, uintptr_t size, const char *name, uintptr_t *length)
{
    int file;

    user.names_used = 0;
    file = archive(image, size) ? find("", name, 1) : -1;
    if (file < 0 || user.file[file].type != '0')
        return NULL;
    *length = user.file[file].size;
    return user.file[file].data;
}

/* ---- loading ---- */

struct image { uint64_t entry, headers, phentsize, phnum, end; const char *interpreter; };

/* The lowest and one past the highest address of the loadable parts of an ELF as it is linked */
static int span(const uint8_t *e, uint64_t size, uint64_t *low, uint64_t *high)
{
    const uint64_t phoff = le(e + 32, 8), phentsize = le(e + 54, 2), phnum = le(e + 56, 2);

    if (!is_elf(e, size) || phentsize < 56 || phoff > size || phnum * phentsize > size - phoff)
        return 0;
    *low = ~0ull, *high = 0;
    for (uint64_t i = 0; i < phnum; i++) {
        const uint8_t *ph = e + phoff + i * phentsize;

        if (le(ph, 4) != 1)
            continue;
        if (le(ph + 16, 8) < *low) *low = le(ph + 16, 8);
        if (le(ph + 16, 8) + le(ph + 40, 8) > *high) *high = le(ph + 16, 8) + le(ph + 40, 8);
    }
    return *high > *low;
}

/* Copies the loadable parts to where they are linked plus bias */
static int load(const uint8_t *e, uint64_t size, uint64_t bias, struct image *image)
{
    const uint64_t phoff = le(e + 32, 8), phentsize = le(e + 54, 2), phnum = le(e + 56, 2);

    *image = (struct image){ .entry = bias + le(e + 24, 8), .phentsize = phentsize, .phnum = phnum };
    for (uint64_t i = 0; i < phnum; i++) {
        const uint8_t *ph = e + phoff + i * phentsize;
        const uint64_t offset = le(ph + 8, 8), address = bias + le(ph + 16, 8), filesz = le(ph + 32, 8), memsz = le(ph + 40, 8);

        if (le(ph, 4) == 3 && offset < size && length_to(e + offset, size - offset) < (int)(size - offset))
            image->interpreter = (const char *)e + offset;
        if (le(ph, 4) != 1)     /* PT_LOAD */
            continue;
        if (!inside(address, memsz) || filesz > memsz || offset > size || filesz > size - offset)
            return 0;
        if (filesz && user.pool && user.parts < PARTS) {
            /* memory on demand: the image's bytes come unit by unit as they are touched (unit_new); units that
               are there already get theirs now */
            user.part[user.parts++] = (typeof(*user.part)){ address, filesz, e + offset };
            for (uint64_t unit = (address - USER_BASE) / USER_UNIT; unit <= (address - USER_BASE + filesz - 1) / USER_UNIT; unit++)
                if (user.unit[unit])
                    parts_to(unit, user.mem + unit * USER_UNIT);
        }
        else if (filesz) {      /* what is only zeros in the image is not touched */
            uint8_t *to = at(address, filesz);

            if (!to)
                return 0;
            memcpy(to, e + offset, filesz);
        }
        if (phoff >= offset && phoff - offset < filesz)
            image->headers = address + (phoff - offset);
        if (address + memsz > image->end)
            image->end = address + memsz;
    }
    return inside(image->entry, 4);
}

#if USER_BO_MB
/* ---- the GPU: V3D 7.1 of the BCM2712, registers as mapped by the firmware (start.c) and named by Linux; or the
   V3D 4.2 of the BCM2711, mapped by raspi/v3d.c. The registers used here have the same places in both. ---- */
#ifdef BCM2712
#define GPU_HUB     0xffffffb000000000ull
#define GPU_CORE    0xffffffb000004000ull
#define GPU_VERSION 7
#elif defined(CM4_MESA)
#define GPU_HUB 0xffffff90fec00000ull
#define GPU_CORE (GPU_HUB+0x4000)
#define GPU_VERSION 4
#else
#define GPU_HUB     0xffffff8100000000ull
#define GPU_CORE    0xffffff8100004000ull
#define GPU_VERSION 4
#endif
#define MMU_ERRORS  ((1u << 27) | (1u << 20) | (1u << 12))
#define MMU_SETTINGS ((1u << 26) | (1u << 25) | (1u << 19) | (1u << 18) | (1u << 16) | (1u << 11) | (1u << 10) | 1u)
enum {
    INT_STS = 0x050, INT_CLR = 0x058, MMUC_CONTROL = 0x1000, MMU_CTL = 0x1200, MMU_PT_PA_BASE = 0x1204, MMU_ILLEGAL_ADDR = 0x1230,
    CTL_SLCACTL = 0x024, CTL_L2TCACTL = 0x030, CTL_L2TFLSTA = 0x034, CTL_L2TFLEND = 0x038,
    CLE_CT0QTS = 0x15c, CLE_CT0QBA = 0x160, CLE_CT1QBA = 0x164, CLE_CT0QEA = 0x168, CLE_CT1QEA = 0x16c,
    CLE_CT0QMA = 0x170, CLE_CT0QMS = 0x174, PTB_BPOA = 0x308, PTB_BPOS = 0x30c, ERR_STAT = 0xf20
};
#define RENDERS 4
static struct {
    int state;                  /* 1 ready, 2 failed */
    uint64_t hz;
    unsigned jobs, spills;
    uint32_t started, done;     /* jobs taken so far (the number of the newest), and the newest whose picture is drawn */
    int failures, reports;      /* failed jobs with no picture drawn in between; failures said in full so far */
    /* Pictures to draw, the oldest first; rendering: the GPU is at the first. held: buffers the job's binner got on
       the way, kept until its picture is drawn. lists: the job's, to start it and for the message if it fails. */
    struct render { uint32_t number, lists[4]; int held[64], holds, tried; } render[RENDERS];
    uint64_t began, drawn_ticks;    /* when the first was started; of those waited for to their end: the time they took, */
    unsigned drawn;                 /* and how many they were */
    int renders, rendering;
    /* a picture to put on the screen once the job with that number is drawn */
    struct { int on; uint32_t after, handle, stride, width, height, x, y, bits; } show;
} gpu;
static int gpu_idle(void);
static int gpu_step(int wait);
/* The finished pictures go straight to the screen where this core paints the guest's screen too */
#if USER_BO_MB && ((defined(BCM2712) && PI5_RTG) || (!defined(BCM2712) && PPC_BOARD))
#define USER_SHOW 1
#else
#define USER_SHOW 0
#endif
#if (defined(BCM2712) && PI5_RTG) || defined(CM4_MESA)
extern volatile uint8_t *pi5_rtg_hole(unsigned x, unsigned y, unsigned w, unsigned h, uint32_t *pitch);
extern volatile uint8_t *pi5_rtg_whole(unsigned w, unsigned h, uint32_t *pitch);
extern unsigned pi5_rtg_size(void);
extern void pi5_rtg_hole_off(void);
#elif USER_SHOW
/* The Pi 4 (boards/rtg.c): the HDMI framebuffer has the size and the depth of the guest's screen, so the whole
   surface is the guest's screen, and a picture for its middle is a rectangle of it like any other. */
extern unsigned rtg_size(void);
extern unsigned rtg_bytes(void);
extern uint8_t *rtg_hole(unsigned x, unsigned y, unsigned w, unsigned h, uint32_t *pitch);
extern void rtg_hole_off(void);
#define pi5_rtg_size rtg_size
#define pi5_rtg_hole_off rtg_hole_off
#define pi5_rtg_hole rtg_hole
static uint8_t *pi5_rtg_whole(unsigned w, unsigned h, uint32_t *pitch)
{
    const unsigned size = rtg_size();

    return w <= size >> 16 && h <= (size & 0xffff) ? rtg_hole(((size >> 16) - w) / 2, ((size & 0xffff) - h) / 2, w, h, pitch) : 0;
}
#endif
static int gpu_busy(unsigned index);

/* The registers are little-endian, the firmware is not */
static uint32_t gpu_reg(uint64_t address) { return __builtin_bswap32(*(volatile uint32_t *)address); }
static void gpu_set(uint64_t address, uint32_t value)
{
    __asm__ volatile("dsb sy":::"memory");
    *(volatile uint32_t *)address = __builtin_bswap32(value);
    __asm__ volatile("dsb sy":::"memory");
}
static uint64_t gpu_now(void) { uint64_t t; __asm__ volatile("mrs %0, CNTPCT_EL0":"=r"(t)); return t; }
static int gpu_settle(uint64_t address, uint32_t bits)      /* 0 once the bits are clear, -1 after 100 ms */
{
    const uint64_t end = gpu_now() + gpu.hz / 10;

    do
        if (!(gpu_reg(address) & bits))
            return 0;
    while (gpu_now() < end);
    return -1;
}
static int gpu_faults(void) { return (gpu_reg(GPU_HUB + INT_STS) & 0x38) || (gpu_reg(GPU_HUB + MMU_CTL) & MMU_ERRORS); }

/* The GPU's page table shows it every page of the zone past ZONE_FIRST at that page's offset in the zone, and
   nothing else. As initGpu() of bcm2712/v3d71.c, which starts the same GPU for the Warp3D driver. */
/* One user of the GPU at a time. taken: a program of the host has it from its start to its end. other: the firmware's
   own driver (bcm2712/v3d71.c, on the PPC's core) is inside a call; it looks at taken after it has set other, the
   host looks at other after it has set taken, so one of the two always sees the other. lost: the host has reset the
   GPU since that driver set it up. */
volatile int user_gpu_taken, user_gpu_other, user_gpu_lost;
/* The GPU as it is after power-on, with the program's tables: for every program (a job of the program before that
   failed or was left half done would otherwise keep it from starting; seen: no run drew anything until the power
   was cut), and after a job that failed. */

static int gpu_fresh(void)
{
#if defined(BCM2712)
    extern void bcm2712_v3d_reset(void);

    {   /* The GPU's bus first: no new reads or writes of memory, and those under way to their end (GMP_CFG's stop
           request and GMP_STATUS, as Linux's v3d_idle_axi() does before the power goes). A reset in the middle
           of a write is not something the memory behind it is safe from. Limit: 100 ms, then the reset anyway. */
        const uint32_t before = gpu_reg(GPU_HUB + 0x600);
        const uint64_t end = gpu_now() + gpu.hz / 10;

        gpu_set(GPU_HUB + 0x604, 2);
        while ((gpu_reg(GPU_HUB + 0x600) & 0x7f7f0008) && gpu_now() < end);
        if ((before & 0x7f7f0038) || (gpu_reg(GPU_HUB + 0x600) & 0x7f7f0038))
            kprintf("[USER] V3D: the GPU's bus at the reset: %08x, after the stop request %08x\n", before, gpu_reg(GPU_HUB + 0x600));
    }
    bcm2712_v3d_reset();
#else
    {   /* maps the registers at its first call; stops the GPU's bus bridges, resets, starts the clock again */
        extern int raspi_v3d_reset(void);

        if (raspi_v3d_reset())
            return -1;
    }
#endif
    if ((gpu_reg(GPU_HUB + 12) & 15) != GPU_VERSION || (gpu_reg(GPU_CORE) >> 24) != GPU_VERSION)
        return -1;
    gpu_set(GPU_HUB + INT_CLR, ~0u);
    gpu_set(GPU_CORE + INT_CLR, ~0u);
    gpu_set(GPU_HUB + MMU_PT_PA_BASE, user.zone >> 12);
    gpu_set(GPU_HUB + MMU_ILLEGAL_ADDR, ((user.zone + 0x400000) >> 12) | (1u << 31));
    gpu_set(GPU_HUB + MMU_CTL, MMU_SETTINGS);
    gpu_set(GPU_HUB + MMUC_CONTROL, 1);
    if (gpu_settle(GPU_HUB + MMU_CTL, 128))
        return -1;
    gpu_set(GPU_HUB + MMU_CTL, MMU_SETTINGS | 4);
    gpu_set(GPU_HUB + MMUC_CONTROL, 3);
    return gpu_settle(GPU_HUB + MMU_CTL, 128) || gpu_settle(GPU_HUB + MMUC_CONTROL, 4) || gpu_faults() ||
           (gpu_reg(GPU_CORE + INT_STS) & 0x3c) ? -1 : 0;
}

static int gpu_start(void)
{
    uint8_t *table = (uint8_t *)(PHYS_VIEW + user.zone);

    gpu.jobs = gpu.spills = 0;
    __asm__ volatile("mrs %0, CNTFRQ_EL0":"=r"(gpu.hz));
    for (uint64_t offset = ZONE_FIRST; offset < ZONE_SIZE; offset += 4096)
        put_le(table + (offset >> 12) * 4, ((user.zone + offset) >> 12) | (3u << 28), 4);  /* valid, writable */
    arm_flush_cache((uintptr_t)table, ZONE_FIRST);
    return gpu_fresh();
}
#endif

/* A piece of the Pi's memory in the program's tree. The pool of tables is the PPC's too and can be nearly empty for a
   moment (mmu_root_map() then refuses, the PPC side gives its tables back when it runs out itself): tried again for
   a while, then given up. */
static int show(uint64_t address, uint64_t memory, uint64_t size, uint64_t kind)
{
    for (uint32_t tries = 0; mmu_root_map(user.ttbr, address, memory | (1ull << 53) | MMU_NG | MMU_ACCESS | MMU_ISHARE |
                                          MMU_ALLOW_EL0 | kind, size) < 0; tries++)
        if (tries == 1000000)
            return -1;
    return 0;
}

/* One program of a kind, in megabytes of memory at memory. -1 and user.reason if it did not start. */
/* pool_megabytes not 0: megabytes of address space, memory on demand from the pool of pool_megabytes at memory */
static int run(const void *given, uintptr_t given_size, uintptr_t memory, unsigned megabytes, int kind, unsigned pool_megabytes)
{
    static uint64_t tree[USER_KINDS];
    const uint8_t *e = given;
    uint64_t size = given_size, low, high, base = 0, sctlr, thread, thread_counter;
    const uint64_t top = USER_BASE + ((uint64_t)megabytes << 20), name = top - 32, random = top - 16;
    struct image program, interpreter = { 0 };
    int code, failed = 0;

    units_back();       /* of the run before, if nothing took them back yet */
    user.reason = USER_NO_ROOM;
    if ((megabytes & 1) || megabytes < 2 * (USER_STACK >> 20) || megabytes > 2048)
        return -1;
    if (pool_megabytes ? (memory & (USER_UNIT - 1)) || megabytes > SPACE_MB || !user_pages_view || !user_pages_show || !user_pages_hide
                       : memory & 0x1fffff)
        return -1;
    user.size = (uint64_t)megabytes << 20;
    user.pool = pool_megabytes ? memory : 0;
    user.units = ((uint64_t)pool_megabytes << 20) / USER_UNIT;
    user.units_most = user.faults = user.units_own = 0;
    user.clear_ticks = 0;
    user.parts = 0;
    user.gpu = USER_BO_MB && kind == USER_GL;
    user.zone_used = 0;
    user.gap = user.interrupts = 0;
    user.files = 0;
    user.names_used = 0;
    user.written = 0;
    user.saves = user.saves_changed = user.saves_off = 0;
    memset(user.fd, 0, sizeof(user.fd));
    user.buffers = user.syncs = user.submits = user.shown = 0;
    user.shown_ticks = user.calls = user.tick_ticks = user.bin_ticks = user.wait_ticks = user.tick_due = 0;
    user.ring_mapped = 0;
    user.fd[0].file = user.fd[1].file = user.fd[2].file = -1;
    if (!is_elf(e, size)) {
        const int init = archive(e, size) ? find("", "init", 1) : -1;

        user.reason = USER_NO_PROGRAM;
        if (init < 0)
            return -1;
        e = user.file[init].data;
        size = user.file[init].size;
    }

    /* One tree for every run of a kind. What an earlier run left in the translation caches under this ASID goes
       first: the shared memory may be somewhere else this time. */
    /* ponytail: a block in one piece is the same place and size on every run of its kind, so nothing of an earlier
       run is taken out of the tree; with memory on demand everything is (units_back, and here for what a run in
       one piece left). */
    if (!tree[kind])
        tree[kind] = mmu_ttbr_new(USER_ASID + kind);
    user.ttbr = tree[kind];
    __asm__ volatile("tlbi aside1is, %0; dsb ish; isb"::"r"((uint64_t)(USER_ASID + kind) << 48));
    if (user.pool) {
        user.reason = USER_NO_TABLES;
        if (!(user.mem = user_pages_view(USER_SIZE)))
            return -1;
        user.paged = USER_SIZE;
        user_pages_hide(user.ttbr, USER_BASE, user.mem, USER_SIZE);
    }
    else {
        user.mem = (uint8_t *)(PHYS_VIEW + memory);
        __asm__ volatile("mrs %0, CNTPCT_EL0":"=r"(user.clear_ticks));
        bzero(user.mem, USER_SIZE);
        __asm__ volatile("mrs %0, CNTPCT_EL0":"=r"(low));
        user.clear_ticks = low - user.clear_ticks;
    }
    user.map = top - USER_STACK;

    /* A program that can be loaded anywhere starts at the block's start, its interpreter comes from below the stack */
    user.reason = is_elf(e, size) ? USER_NO_ROOM : USER_NO_PROGRAM;
    if (!span(e, size, &low, &high) || !load(e, size, low < USER_BASE ? USER_BASE - (low & ~0xffffull) : 0, &program))
        return -1;
    user.brk = user.brk_min = user.brk_most = (program.end + 0xfff) & ~0xfffull;
    if (user.brk > user.map)    /* the image reaches into the stack */
        return -1;
    if (program.interpreter) {
        const int ld = find("", program.interpreter, 1);

        user.reason = USER_NO_PROGRAM;
        if (ld < 0 || !span(user.file[ld].data, user.file[ld].size, &low, &high))
            return -1;
        user.reason = USER_NO_ROOM;
        user.map = (user.map - (high - (low & ~0xffffull))) & ~0xffffull;
        base = user.map - (low & ~0xffffull);
        if (user.map < user.brk || !load(user.file[ld].data, user.file[ld].size, base, &interpreter))
            return -1;
    }

    /* What Linux leaves on the stack: argc, argv, envp, then pairs of the auxiliary vector (program headers, their
       size and count, page size, where the interpreter is, entry, FP and SIMD present, 16 random bytes).
       Limit: the random bytes are zeros. */
    const uint64_t start[] = { 1, name, 0, 0, 3, program.headers, 4, program.phentsize, 5, program.phnum, 6, 4096,
                               7, base, 9, program.entry, 16, 3, 25, random, 0, 0 };
    const uint64_t stack = top - 32 - sizeof(start);
    uint8_t *const first = at(stack, top - stack);

    if (!first)     /* the pool is smaller than the image */
        return -1;
    memcpy(first + (name - stack), "user", 5);
    for (unsigned i = 0; i < sizeof(start) / sizeof(*start); i++)
        put_le(first + 8 * i, start[i], 8);
    flush_block();

    for (uint64_t offset = 0; !user.pool && offset < USER_SIZE; offset += 0x200000)
        failed |= show(USER_BASE + offset, memory + offset, 0x200000, MMU_ATTR_CACHED);
#if USER_BO_MB
    /* The zone is uncached for the program, as buffers of the GPU are under Linux: what it writes is there for
       the GPU and the other way round. The firmware clears it through its own cached view and flushes that. */
    gpu.renders = gpu.rendering = gpu.show.on = 0;
    gpu.started = gpu.done = gpu.drawn = 0;
    gpu.failures = gpu.reports = 0;
    gpu.drawn_ticks = 0;
    gpu.state = 2;      /* a program without the GPU: its jobs are refused */
    if (user.gpu) {
    user.zone = memory == USER_HOST_AT ? USER_ZONE_AT : memory + USER_SIZE;
    user.zone_used = ZONE_FIRST;
    bzero((void *)(PHYS_VIEW + user.zone), ZONE_SIZE);
    for (uint64_t offset = ZONE_FIRST; offset < ZONE_SIZE; offset += 0x200000)
        failed |= show(ZONE_BASE + offset, user.zone + offset, 0x200000, MMU_ATTR_UNCACHED);
    __atomic_store_n(&user_gpu_taken, 1, __ATOMIC_SEQ_CST);
    __asm__ volatile("mrs %0, CNTFRQ_EL0":"=r"(gpu.hz));
    for (uint64_t end = gpu_now() + gpu.hz; __atomic_load_n(&user_gpu_other, __ATOMIC_SEQ_CST) && gpu_now() < end; );   /* its call gives up after half a second */
#ifdef CM4_MESA
    if (__atomic_load_n(&user_gpu_other, __ATOMIC_SEQ_CST)) {
        __atomic_store_n(&user_gpu_taken, 0, __ATOMIC_SEQ_CST);
        user.reason = USER_BUSY;
        return -1;
    }
#endif
    __atomic_store_n(&user_gpu_lost, 1, __ATOMIC_SEQ_CST);
    gpu.state = gpu_start() ? 2 : 1;
    arm_flush_cache(PHYS_VIEW + user.zone, ZONE_SIZE);
    kprintf("[USER] V3D: %s\n", gpu.state == 1 ? "the GPU takes the jobs" : "the GPU did not start, jobs are refused");
    }
#endif
    if (failed) {
        kprintf("[USER] no translation tables for the program\n");
#if USER_BO_MB
        if (user.gpu)
            __atomic_store_n(&user_gpu_taken, 0, __ATOMIC_SEQ_CST);
#endif
        user.reason = USER_NO_TABLES;
        return -1;
    }
    user.reason = USER_OK;
    __asm__ volatile("mrs %0, MPIDR_EL1":"=r"(user.core));
#ifdef CORE_2711
    user.core = direct_cpu_id(user.core);
#endif

    __asm__ volatile("mrs %0, TTBR0_EL1; mrs %1, SCTLR_EL1; mrs %2, TPIDR_EL0":"=r"(user.shared), "=r"(sctlr), "=r"(thread));
    __asm__ volatile("msr SCTLR_EL1, %0; isb"::"r"(sctlr & ~(1ull << 24)));     /* E0E off: little-endian data at EL0 */
    __asm__ volatile("msr TTBR0_EL1, %0; isb"::"r"(user.ttbr));
    __asm__ volatile("mrs %0, CNTKCTL_EL1":"=r"(thread_counter));
    __asm__ volatile("msr CNTKCTL_EL1, %0; isb"::"r"(thread_counter | 3));  /* the program may read the timer's counters, as under Linux */
    user.state = 1;
    __asm__ volatile("mrs %0, CNTPCT_EL0":"=r"(user.left));
    code = user_enter(program.interpreter ? interpreter.entry : program.entry, stack, user_host_irq ? 0x340 : 0x3c0);
    user.state = 0;
    __asm__ volatile("msr CNTKCTL_EL1, %0; isb"::"r"(thread_counter));
#if USER_BO_MB && !USER_SHOW
    if (user.gpu)
        gpu_idle();
#endif
#if USER_SHOW
    if (user.gpu) {
        uint64_t hz;

        gpu.show.on = 0;
        gpu_idle();
        pi5_rtg_hole_off();     /* the guest's own picture is back where the program's pictures were */
        __asm__ volatile("mrs %0, CNTFRQ_EL0":"=r"(hz));
        if (user.shown)
            kprintf("[USER] V3D: %d pictures to the screen, %d microseconds each\n", (int)user.shown,
                    (int)(user.shown_ticks * 1000000 / hz / user.shown));
        kprintf("[USER] %d system calls; milliseconds: %d in the core's other work, %d in the binner, %d waiting for pictures\n",
                (int)user.calls, (int)(user.tick_ticks * 1000 / hz), (int)(user.bin_ticks * 1000 / hz), (int)(user.wait_ticks * 1000 / hz));
        kprintf("[USER] V3D: %d jobs; %d pictures waited for to their end took %d microseconds each on the GPU\n", (int)gpu.jobs,
                (int)gpu.drawn, (int)(gpu.drawn ? gpu.drawn_ticks * 1000000 / hz / gpu.drawn : 0));
    }
#endif
#if USER_BO_MB
    if (user.gpu)
        __atomic_store_n(&user_gpu_taken, 0, __ATOMIC_SEQ_CST);
#endif
    __asm__ volatile("msr TTBR0_EL1, %0; isb"::"r"(user.shared));
    __asm__ volatile("msr SCTLR_EL1, %0; isb"::"r"(sctlr));
    __asm__ volatile("msr TPIDR_EL0, %0"::"r"(thread));     /* the 68k core keeps the 68k's SR there */
    return code;
}

int user_host_run(const void *image, uintptr_t size, uintptr_t memory) { return run(image, size, memory, USER_HOST_MB, USER_GL, 0); }

/* Programs kept for later, one of each kind (its archive, its block of memory), and their runs from the loop of a
   core that waits, each time one is asked for: tick is called on every system call for the core's own duties and
   ends the program when it returns not 0. One is asked for at a time, from the asking to the end of the run, and
   whoever asks meanwhile is refused.
   The one with the GPU is asked for through a register (the monitor port's): writing "GLRN" asks, reading gives
   'G', the last exit code, the number of runs, and bits: 0 a program is kept, 1 it runs, 2 it is asked for. */
static struct {
    struct { const void *image; uintptr_t size; uint64_t memory; uint32_t megabytes, pool_megabytes; volatile uint32_t runs, code; } program[USER_KINDS];
    uint64_t ring;
    struct user_session session;        /* which run is asked for, which is told to end (user_session.h) */
    uint32_t running;                   /* the session the waiting core has, 0 if none */
    volatile uint32_t taken, last, ring_guest;      /* taken: the waiting core has it; last: status of the run before */
} held;
#define TOLD_TO_END user_session_told(&held.session, held.running)

#if PPC_BOARD && BPPC_LOW_HOST
_Static_assert(!BPPC_EXTRA_RAM || USER_HOST_END <= BPPC_EXTRA_PA, "the program and the archive end where the extra memory of the PPC starts");
_Static_assert(USER_ZONE_AT + ZONE_SIZE <= 0x7f800000ull, "the zone ends where the Pi's second block does");
#endif

/* Register 62 is the one above. Register 61 holds where the guest keeps the memory it shares with the program
   (the ring of Drivers/GL): the physical address as the guest knows it, a multiple of 4 KiB with USER_SHARED_SIZE
   bytes of the board's memory behind it; the program gets it by mapping the device node 240:0.
   Limit: boards whose memory the Pi holds at the same address (the Pi 5 and the Compute Module 5). */
uint32_t user_host_port(unsigned r, int write, uint32_t value)
{
    if (r == 61) {      /* an address of the PPC's memory: taken if that piece is one piece of the Pi's memory too */
#if PPC_BOARD
        extern uint64_t BPPCRamHost(uint32_t address, uint32_t bytes);
        const uint64_t at = write && !user_session_now(&held.session) && !(value & 0xfff) ? BPPCRamHost(value, USER_SHARED_SIZE) : 0;

        if (at && !(at & 0xfff))
            held.ring = at, held.ring_guest = value;
#endif
        return held.ring_guest;
    }
    if (write) {
        if (value == 0x474c524e)
            user_host_start(USER_GL, NULL);
        return 0;
    }
    {
        /* The guest releases DMA memory when BOTH busy bits go low.
           EL0 is only part of the lifetime: keep ownership through loading,
           gpu_idle, cleanup and publication of the exit code. The monitor
           is the single producer. A concurrent end can only delay idle. */
        const unsigned owner = user_session_now(&held.session) & 0xff;
        const unsigned busy = owner == USER_GL + 1 ?
            (__atomic_load_n(&held.taken, __ATOMIC_ACQUIRE) ? 2u : 4u) : 0u;
        return 0x47000000 | (held.program[USER_GL].code & 0xff) << 16 | (held.program[USER_GL].runs & 0xff) << 8 |
               busy | !!held.program[USER_GL].image;
    }
}

void user_host_keep_as(int kind, const void *image, uintptr_t size, uint64_t memory, unsigned megabytes)
{
    held.program[kind].image = image;
    held.program[kind].size = size;
    held.program[kind].memory = memory;
    held.program[kind].megabytes = megabytes;
    held.program[kind].pool_megabytes = 0;
}

void user_host_keep_on_demand(int kind, const void *image, uintptr_t size, uint64_t pool, unsigned pool_megabytes, unsigned megabytes)
{
    user_host_keep_as(kind, image, size, pool, megabytes);
    held.program[kind].pool_megabytes = pool_megabytes;
}

static volatile uint64_t calendar;  /* what is added to the seconds since the Pi started: user_host_calendar() */

void user_host_calendar(uint64_t seconds)
{
    uint64_t ticks, hz;

    __asm__ volatile("mrs %0, CNTPCT_EL0; mrs %1, CNTFRQ_EL0":"=r"(ticks), "=r"(hz));
    __atomic_store_n(&calendar, seconds ? seconds - ticks / hz : 0, __ATOMIC_SEQ_CST);
}

void user_host_units(uint32_t *now, uint32_t *most, uint32_t *faults)
{
    if (now) *now = user.units_used;
    if (most) *most = user.units_most;
    if (faults) *faults = user.faults;
}

void user_host_keep(const void *image, uintptr_t size) { user_host_keep_as(USER_GL, image, size, USER_HOST_AT, USER_HOST_MB); }

int user_host_start(int kind, uint32_t *session)
{
    uint32_t taken;

    if ((unsigned)kind >= USER_KINDS || !held.program[kind].image)
        return USER_NO_PROGRAM;
    if (!(taken = user_session_start(&held.session, kind)))
        return USER_BUSY;
    if (session)
        *session = taken;
    __asm__ volatile("dsb ishst; sev":::"memory");
    return USER_OK;
}

/* Limit: the program is stopped inside its next system call, or at the next interrupt where the platform passes
   them on (user_host_interrupt); without those, one that makes no system calls runs on. */
void user_host_stop(uint32_t session)
{
    user_session_stop(&held.session, session);
    __asm__ volatile("dsb ishst; sev":::"memory");
}

/* For what the platform does on the program's behalf and may wait in (the play device's calls, tick): not 0 once the
   run is told to end, so that a wait is given up */
int user_host_told(void)
{
    return TOLD_TO_END;
}

uint32_t user_host_status(void)
{
    const uint32_t go = user_session_now(&held.session);

    if (!go)
        return held.last;
    return (user_session_told(&held.session, go) ? USER_STOPPING : __atomic_load_n(&held.taken, __ATOMIC_ACQUIRE) && user.state == 1 ? USER_RUNNING : USER_LOADING) |
           ((go & 0xff) - 1) << 8;
}

int user_host_code(int kind) { return (int)held.program[kind].code; }

void user_host_unpack(void) { /* already unpacked and authenticated by the private loader */ }

static void saves_out(void);

void user_host_held(int (*tick)(void))
{
    const uint32_t session = user_session_now(&held.session);
    const int kind = (int)(session & 0xff) - 1;
    uint64_t hz;

    if (!session)
        return;
    held.running = session;
    __atomic_store_n(&held.taken, 1, __ATOMIC_RELEASE);
    user_host_unpack();     /* nothing to do when the start-up code has done it */
    user_host_tick = tick;
    kprintf("[USER] program from the archive of %d bytes, memory at %p\n", (int)held.program[kind].size, (void *)held.program[kind].memory);
    user.reason = USER_STOPPED;
    user.calls = 0;
    held.program[kind].code = TOLD_TO_END ? -2 :    /* before it began */
        run(held.program[kind].image, held.program[kind].size, held.program[kind].memory, held.program[kind].megabytes, kind,
            held.program[kind].pool_megabytes);
#ifdef CM4_MESA_PROFILE
    extern void cm4_gl_event(const char *,const uint64_t *,unsigned);
    const uint64_t done[]={held.program[kind].code,user.shown,user.map,user.brk,user.buffers,gpu.reports};
    cm4_gl_event("GLDONE ",done,sizeof done/sizeof *done);
#endif
    /* it ran, and ended by itself, was told to, or was ended for want of memory or tables: what it had closed is whole */
    if ((user.reason == USER_OK || user.reason == USER_STOPPED || user.reason == USER_NO_MEMORY || user.reason == USER_NO_TABLES) && user.calls)
        saves_out();
    kprintf("[USER] exit code %d\n", (int)held.program[kind].code);
    /* how much of what it was given the program took */
    if (user.reason == USER_OK || user.reason == USER_FAULT || user.reason == USER_NO_MEMORY || (user.reason == USER_STOPPED && user.calls)) {
        kprintf("[USER] memory taken: %d KiB of %d MiB for the program, %d KiB of %d MiB for the GPU\n",
                (int)((user.brk_most - USER_BASE + USER_BASE + USER_SIZE - user.map) >> 10),
                (int)(USER_SIZE >> 20), (int)(user.zone_used >> 10), user.gpu ? (int)USER_BO_MB : 0);
        __asm__ volatile("mrs %0, CNTFRQ_EL0":"=r"(hz));
        if (user.pool)
            kprintf("[USER] memory on demand: %d KiB of the pool's %d KiB at most, %d aborts of the program answered, %d units for the firmware's own accesses, cleared in %d microseconds\n",
                    (int)(user.units_most * (USER_UNIT >> 10)), (int)(user.units * (USER_UNIT >> 10)), (int)user.faults, (int)user.units_own,
                    (int)(user.clear_ticks * 1000000 / hz));
        else
            kprintf("[USER] the block was cleared in %d microseconds\n", (int)(user.clear_ticks * 1000000 / hz));
        kprintf("[USER] %d system calls, %d interrupts, at most %d microseconds in one go\n", (int)user.calls, (int)user.interrupts,
                (int)(user.gap * 1000000 / hz));
    }
    units_back();
    user_host_tick = NULL;
    /* a run that was told to end, or ended by itself, leaves nothing asked for; one that could not start or faulted says why */
    held.last = (user.reason == USER_OK || user.reason == USER_STOPPED ? USER_IDLE : USER_ERROR) | kind << 8 | user.reason << 16;
    __atomic_store_n(&held.taken, 0, __ATOMIC_RELEASE);
    held.program[kind].runs++;
    held.running = 0;
    user_session_end(&held.session);
}

/* ---- system calls ---- */

static void leave(int code) { user.state = 2; user.code = code; }

static void console(const uint8_t *text, uint64_t length)
{
#ifdef CM4_MESA_PROFILE
    extern void cm4_gl_output(const uint8_t *, uint64_t);
    cm4_gl_output(text, length);
#else
    for (uint64_t i = 0; i < length; i++)
        kprintf("%c", text[i]);
#endif
}

/* The file behind a descriptor, NULL for the console and for none */
static struct file *file_of(uint64_t fd)
{
    fd = (uint32_t)fd;      /* a descriptor is 32 bits: the caller need not have cleared the rest of the register */
    return fd < FDS && user.fd[fd].file > 0 ? &user.file[user.fd[fd].file - 1] : NULL;
}

/* The file a call names with a directory descriptor (-100: the root) and a path; -1 if there is none */
static int named(uint64_t dirfd, uint64_t path, int follow)
{
    const char *text = text_at(path);
    const struct file *dir = (int)dirfd == -100 ? &user.file[0] : file_of(dirfd);

    if (!text || !dir || !user.files)
        return -1;
    return find(dir->name, text, follow);
}

static int open_fd(int file)
{
    for (int fd = 3; fd < FDS; fd++) {
        if (!user.fd[fd].file) {
            user.fd[fd].file = file + 1;
            user.fd[fd].at = 0;
            user.fd[fd].mode = 0;
            return fd;
        }
    }
    return -EMFILE;
}

static int64_t put_stat(uint64_t address, const struct file *f)
{
    uint8_t *st = at(address, 128);
    const int shared = f && f->type == '3' && f->device == SHARED_DEVICE;
    const uint32_t mode = !f ? 020620 : shared ? 0100660 : f->type == '5' ? 040755 : f->type == '2' ? 0120777 : f->type == '3' ? 020660 : 0100755;

    if (!st)
        return -EFAULT;
    bzero(st, 128);
    put_le(st, 1, 8);                                   /* st_dev */
    put_le(st + 8, f ? f - user.file + 1 : 1, 8);       /* st_ino */
    put_le(st + 16, mode, 4);
    put_le(st + 20, 1, 4);                              /* st_nlink */
    put_le(st + 32, f ? f->device : 0x8800, 8);         /* st_rdev */
    put_le(st + 48, shared ? USER_SHARED_SIZE : f && f->type == '0' ? f->size : 0, 8);
    put_le(st + 56, 4096, 4);                           /* st_blksize */
    return 0;
}

/* Bytes of a file into the program's memory; what the file does not have stays as it is */
static uint64_t copy(const struct file *f, uint64_t offset, uint8_t *to, uint64_t length)
{
    if (f->type != '0' || offset >= f->size)
        return 0;
    if (length > f->size - offset)
        length = f->size - offset;
    memcpy(to, f->data + offset, length);
    return length;
}

static int64_t map(uint64_t *x)
{
    const uint64_t length = (x[1] + 0xfff) & ~0xfffull;
    const int fixed = x[3] & 0x10, memory = x[3] & 0x20;
    const struct file *f = memory ? NULL : file_of(x[4]);
    uint64_t address = x[0];
    uint8_t *to;

    if (f && f->type == '3' && f->device == SHARED_DEVICE) {    /* the memory shared with the PPC, right above the program's own */
        if (length > USER_SHARED_SIZE || x[5])
            return -EINVAL;
        for (uint64_t offset = 0; !user.ring_mapped && offset < USER_SHARED_SIZE; offset += 4096)
            if (show(USER_BASE + USER_SIZE + offset, (held.ring ? held.ring : USER_SHARED_AT) + offset, 4096, MMU_ATTR_CACHED))
                return -ENOMEM;
        user.ring_mapped = 1;
        return USER_BASE + USER_SIZE;
    }
    if (f && f->type == '3') {      /* a buffer of the V3D device, named by what its MMAP_BO call gave */
        const uint64_t handle = x[5] >> 12;

        return handle - 1 < user.buffers && !user.buffer[handle - 1].free && length <= user.buffer[handle - 1].size ?
               (int64_t)user.buffer[handle - 1].address : -EINVAL;
    }
    if (!length || length < x[1] || (!memory && (!f || f->type != '0')))
        return -EINVAL;
    if (!fixed) {
        if (length > user.map - user.brk)
            return -ENOMEM;
        address = user.map -= length;       /* never handed out before: still zero */
    }
    if (!inside(address, length) || (address & 0xfff))
        return -EINVAL;
    if (fixed)
        clear(address, length);
    if (f) {
        if (!(to = at(address, length)))
            return -ENOMEM;
        copy(f, x[5], to, length);
        /* Code may have come in: the firmware wrote it through its own view of the block */
        arm_flush_cache((uintptr_t)to, length);
        __asm__ volatile("ic ialluis; isb");
    }
    return address;
}

/* ---- the V3D device ---- */

static void put_text(uint8_t *a, int length_at, const char *text)
{
    const uint64_t length = strlen(text), room = le(a + length_at, 8);
    uint8_t *to = at(le(a + length_at + 8, 8), room < length ? room : length);

    if (to)
        memcpy(to, text, room < length ? room : length);
    put_le(a + length_at, length, 8);
}

/*
    A buffer of the V3D device: its index, -1 if there is no room. With a GPU the buffers come from their zone and
    the GPU sees each at its offset there; without one they are pieces of the program's memory and that address
    stands for the GPU's. A closed buffer is handed out again, cleared.
    Limit: only to a request of exactly its size.
*/
static int buffer_new(uint64_t length)
{
    unsigned i;

#if USER_BO_MB
    gpu_step(0);
#endif
    for (i = 0; i < user.buffers; i++)
        if (user.buffer[i].free && user.buffer[i].size == length
#if USER_BO_MB
            && !gpu_busy(i)     /* a picture not drawn yet still uses that one */
#endif
           )
            break;
#if USER_BO_MB
    if (i == user.buffers && (i == BUFFERS || length > ZONE_SIZE - user.zone_used)) {
        gpu_idle();             /* no room for a new one: then one of those, once the pictures are drawn */
        for (i = 0; i < user.buffers; i++)
            if (user.buffer[i].free && user.buffer[i].size == length)
                break;
    }
#endif
    if (i < user.buffers) {
#if USER_BO_MB
        bzero((void *)(PHYS_VIEW + user.zone + user.buffer[i].gpu), length);
        arm_flush_cache(PHYS_VIEW + user.zone + user.buffer[i].gpu, length);
#else
        bzero(at(user.buffer[i].address, length), length);
#endif
        user.buffer[i].free = 0;
        return i;
    }
    if (i == BUFFERS)
        return -1;
#if USER_BO_MB
    if (length > ZONE_SIZE - user.zone_used)
        return -1;
    user.buffer[i].gpu = user.zone_used;
    user.buffer[i].address = ZONE_BASE + user.zone_used;
    user.zone_used += length;
#else
    if (length > user.map - user.brk)
        return -1;
    user.map -= length;
    user.buffer[i].gpu = user.buffer[i].address = user.map;
#endif
    user.buffer[i].size = length;
    user.buffer[i].free = 0;
    user.buffer[i].job = 0;
    user.buffers++;
    return i;
}

#if USER_SHOW
/* The picture in a buffer goes to the screen: bytes from row to row, width, height, where on the guest's screen, up:
   the rows run from the bottom. Pixels are blue, green, red and a byte that is not used, as the HDMI surface has
   them. The rectangle is the program's from now on: the scanout paints around it until the program ends or the
   guest changes its screen.
   Limit: copied by this core; nothing is said to a guest whose own windows lie over the place. */

/* bits: 1 the rows run from the bottom; 4 not at x, y of the guest's screen but in the middle of the whole surface,
   which is then the program's */
static int gpu_show(uint32_t handle, uint32_t stride, uint32_t width, uint32_t height, uint32_t x, uint32_t y, uint32_t bits)
{
    const uint32_t up = bits & 1;
    const uint64_t start = gpu_now();
    volatile uint8_t *to;
    const uint8_t *from;
    uint32_t pitch;

    if (handle - 1 >= user.buffers || user.buffer[handle - 1].free || !width || !height || width > 4096 || height > 4096 ||
        stride < width * 4 || (uint64_t)stride * height > user.buffer[handle - 1].size)
        return -EINVAL;
    if (!(to = bits & 4 ? pi5_rtg_whole(width, height, &pitch) : pi5_rtg_hole(x, y, width, height, &pitch)))
        return -ENODEV;
    /* The GPU wrote the picture past this core's caches: what the cached view remembers of it goes first */
    from = (const uint8_t *)(PHYS_VIEW + user.zone + user.buffer[handle - 1].gpu);
    for (uint64_t line = (uint64_t)from & ~63ull; line < (uint64_t)from + (uint64_t)stride * height; line += 64)
        __asm__ volatile("dc ivac, %0"::"r"(line));
    __asm__ volatile("dsb sy");
#if !defined(BCM2712) && !defined(CM4_MESA)
    if (rtg_bytes() == 2) {     /* a screen of 16 bits: red 5, green 6, blue 5, the low byte first */
        for (uint32_t row = 0; row < height; row++) {
            const uint8_t *in = from + (uint64_t)(up ? height - 1 - row : row) * stride;
            uint8_t *out = (uint8_t *)to + (uint64_t)row * pitch;

            for (uint32_t i = 0; i < width; i++, in += 4) {
                out[2 * i] = (in[1] & 0x1c) << 3 | in[0] >> 3;
                out[2 * i + 1] = (in[2] & 0xf8) | in[1] >> 5;
            }
        }
    } else
#endif
    for (uint32_t row = 0; row < height; row++) {
        const uint32_t *in = (const uint32_t *)(from + (uint64_t)(up ? height - 1 - row : row) * stride);
        uint32_t *out = (uint32_t *)(to + (uint64_t)row * pitch);

        for (uint32_t i = 0; i < width; i++)
            out[i] = in[i] | __builtin_bswap32(0xff000000u);    /* the surface's fourth byte has to be full */
    }
    user.shown++;
    user.shown_ticks += gpu_now() - start;
#ifdef CM4_MESA_PROFILE
    /* Cumulative counters. Binning and wait intervals can overlap. */
    if (!(user.shown & 127)) {
        extern void cm4_gl_profile(const uint64_t *, unsigned);
        const uint64_t v[] = {gpu_now(), gpu.hz, user.shown, user.shown_ticks,
            user.bin_ticks, user.wait_ticks, gpu.jobs, gpu.drawn, gpu.drawn_ticks, user.calls};
        cm4_gl_profile(v, sizeof(v) / sizeof(*v));
    }
#endif
    return 0;
}
#endif

#if USER_BO_MB
/* A job from its lists to the picture: the binner first if there is a binning list, then the renderer. The order
   of writes is that of gpu_start() above and of the Linux driver's v3d_bin_job_run() and v3d_render_job_run();
   the driver's interrupts are polled here.
   The call returns when the job's lists of tiles are written: its picture waits its turn (RENDERS of them at most)
   and the program goes on meanwhile; the next job's binner runs beside the renderer, as under Linux. gpu_step()
   moves the pictures on: at every system call, and where something waits for them.
   A GPU that did not answer in two seconds or reported a fault takes no more jobs until the next power-on.
   A buffer is in use until the picture of the last job that names it (in its list of handles, or given to its
   binner on the way) is drawn. */
static int gpu_busy(unsigned index)
{
    return gpu.state == 1 && (int32_t)(user.buffer[index].job - gpu.done) > 0;
}

static int gpu_caches(uint32_t clear)
{
    gpu_set(GPU_CORE + CTL_L2TFLSTA, 0);
    gpu_set(GPU_CORE + CTL_L2TFLEND, ~0u);
    if (gpu_settle(GPU_CORE + CTL_L2TCACTL, 1))
        return -1;
    gpu_set(GPU_CORE + CTL_L2TCACTL, 1);
    gpu_set(GPU_CORE + CTL_SLCACTL, 0x0f0f0f0f);
    if (gpu_settle(GPU_CORE + CTL_L2TCACTL, 1))
        return -1;
    if (gpu_faults() || (gpu_reg(GPU_CORE + INT_STS) & 0x30))
        return -1;
    gpu_set(GPU_CORE + INT_CLR, clear);     /* what an earlier job left of its own stage */
    return 0;
}

/* A job failed (stage 0: the caches before it, 1: its lists of tiles, 2: the caches before its picture, 3: its
   picture). Said in full the first time, in a line after that. Then the GPU is put back as after power-on, as Linux
   does with a job that hangs, and the pictures that wait go on from the oldest (the caller decides about the one
   that failed). Three failures with no picture drawn in between: the GPU counts as failed, jobs are refused. */
static void gpu_failed(int stage, uint32_t irq, const uint32_t *lists)
{
    /* hub: MMU_CTL, MMU_VIO_ID (who), MMU_VIO_ADDR (where, in units of MMU_DEBUG_INFO's width), MMU_DEBUG_INFO */
    kprintf("[USER] V3D: job %d failed at stage %d: core %08x hub %08x mmu %08x by %08x at %08x (%08x), error %08x, lists %08x-%08x %08x-%08x\n",
            (int)(stage == 3 || stage == 2 ? gpu.render[0].number : gpu.started), stage, irq, gpu_reg(GPU_HUB + INT_STS),
            gpu_reg(GPU_HUB + MMU_CTL), gpu_reg(GPU_HUB + 0x122c), gpu_reg(GPU_HUB + 0x1234), gpu_reg(GPU_HUB + 0x1238),
            gpu_reg(GPU_CORE + ERR_STAT), lists[0], lists[1], lists[2], lists[3]);
    /* CT1CS, CT1CA, CT1EA; CT0CS, CT0CA; PCS, BFC, RFC (as Linux's v3d_regs.h names them) */
    kprintf("[USER] V3D: %d taken, %d drawn, %d waiting; renderer %08x at %08x to %08x; binner %08x at %08x; pipeline %08x, frames %d %d\n",
            (int)gpu.started, (int)gpu.done, gpu.renders, gpu_reg(GPU_CORE + 0x104), gpu_reg(GPU_CORE + 0x114), gpu_reg(GPU_CORE + 0x10c),
            gpu_reg(GPU_CORE + 0x100), gpu_reg(GPU_CORE + 0x110), gpu_reg(GPU_CORE + 0x130), (int)gpu_reg(GPU_CORE + 0x134),
            (int)gpu_reg(GPU_CORE + 0x138));
    /* the list of the picture that failed, and the buffers there are: to see what it was about to write where */
    if (!gpu.reports++) {
        if (lists[2] >= ZONE_FIRST && lists[3] > lists[2] && lists[3] <= ZONE_SIZE) {
            const uint8_t *list = (const uint8_t *)(PHYS_VIEW + user.zone + lists[2]);

            for (uint32_t i = 0; i < lists[3] - lists[2] && i < 384; i += 32) {
                kprintf("[USER] V3D: list +%03x:", (unsigned)i);
                for (uint32_t k = i; k < i + 32 && k < lists[3] - lists[2]; k++)
                    kprintf(" %02x", list[k]);
                kprintf("\n");
            }
        }
        for (unsigned i = 0; i < user.buffers; i += 6) {
            kprintf("[USER] V3D: buffers from %d:", (int)i + 1);
            for (unsigned k = i; k < i + 6 && k < user.buffers; k++)
                kprintf(" %08x+%x%s job %d;", user.buffer[k].gpu, (unsigned)user.buffer[k].size, user.buffer[k].free ? " free" : "", (int)user.buffer[k].job);
            kprintf("\n");
        }
    }
    gpu.rendering = 0;      /* the picture that was being drawn is drawn again from its beginning */
    if (++gpu.failures >= 3 || gpu_fresh()) {
        kprintf("[USER] V3D: the GPU counts as failed, jobs are refused from here\n");
        gpu.state = 2;
        for (int i = 0; i < gpu.renders; i++)
            while (gpu.render[i].holds)
                user.buffer[gpu.render[i].held[--gpu.render[i].holds]].free = 1;
        gpu.renders = gpu.show.on = 0;
        gpu.done = gpu.started;
    }
}

/* What the GPU has drawn is taken off its list, a picture that waited for that goes to the screen, the next one is
   started. wait: until the picture being drawn is drawn (else only looked at). -1: the GPU counts as failed. */
static int gpu_step(int wait)
{
    struct render *r = &gpu.render[0];

    if (gpu.state != 1)
        return -1;
    if (gpu.renders && gpu.rendering) {
        const uint64_t from = gpu_now();
        int drawn = 0;

        if (wait)
            user_host_stage = 4;
        for (;;) {
            const uint32_t irq = gpu_reg(GPU_CORE + INT_STS);

            const int made_up = 0;

            if (made_up || gpu_faults() || (irq & 0x30) || gpu_now() - gpu.began > 2 * gpu.hz) {
                gpu_failed(3, irq, r->lists);
                if (gpu.state != 1)
                    return -1;
                if (!r->tried++)    /* once more; a second time it is given up and the next one goes on */
                    goto start;
                kprintf("[USER] V3D: the picture of job %d is not drawn\n", (int)r->number);
                break;
            }
            if (irq & 1) {
                drawn = 1;
                break;
            }
            if (!wait)
                return 0;
        }
        if (drawn)
            gpu.failures = 0;
        if (wait && drawn) {
            user.wait_ticks += gpu_now() - from;
            gpu.drawn_ticks += gpu_now() - gpu.began;
            gpu.drawn++;
        }
        while (r->holds)
            user.buffer[r->held[--r->holds]].free = 1;
        gpu.jobs++;
        gpu.done = r->number;
        gpu.rendering = 0;
        gpu.renders--;
        for (int i = 0; i < gpu.renders; i++)
            gpu.render[i] = gpu.render[i + 1];
    }
    if (!gpu.renders)
        gpu.done = gpu.started;
#if USER_SHOW
    /* before the next one is started: that may draw into the same buffer */
    if (gpu.show.on && (int32_t)(gpu.done - gpu.show.after) >= 0) {
        gpu.show.on = 0;
        gpu_show(gpu.show.handle, gpu.show.stride, gpu.show.width, gpu.show.height, gpu.show.x, gpu.show.y, gpu.show.bits);
    }
#endif
start:
    if (gpu.renders && !gpu.rendering) {
        if (gpu_caches(1)) {
            gpu_failed(2, gpu_reg(GPU_CORE + INT_STS), r->lists);
            if (gpu.state != 1 || gpu_caches(1)) {
                gpu.state = 2;
                return -1;
            }
        }
        gpu_set(GPU_CORE + CLE_CT1QBA, r->lists[2]);
        gpu_set(GPU_CORE + CLE_CT1QEA, r->lists[3]);
        gpu.began = gpu_now();
        gpu.rendering = 1;
    }
    return 0;
}

/* Every picture is drawn: 0, or -1 if the GPU counts as failed. */
static int gpu_idle(void)
{
    while (gpu.state == 1 && gpu.renders)
        gpu_step(1);
    return gpu_step(0);
}

static int64_t gpu_submit(const uint8_t *a)
{
    const uint32_t bin = le(a, 4), bin_end = le(a + 4, 4), render = le(a + 8, 4), render_end = le(a + 12, 4);
    const uint32_t lists[4] = { bin, bin_end, render, render_end }, next = gpu.started + 1;
    int spill[64], spills = 0, stage = 0, starved = 0;
    struct render *r;
    uint32_t irq = 0;
    uint64_t end;
    const uint64_t from = gpu_now();
    const uint32_t handles = le(a + 48, 4);
    const uint8_t *handle = handles ? at(le(a + 40, 8), 4ull * handles) : NULL;

    if (gpu.state != 1)
        return -EIO;
    if (handles && !handle)
        return -EFAULT;
    for (uint32_t i = 0; i < handles; i++)
        if (le(handle + 4 * i, 4) - 1 < user.buffers)
            user.buffer[le(handle + 4 * i, 4) - 1].job = next;
    if (bin != bin_end) {
        if (gpu_caches(~1u))        /* not the renderer's: an earlier picture may still be drawn */
            goto failed;
        stage = 1;
        /* What is left of the extra memory an earlier job got is not this job's: that piece goes when the earlier
           picture is drawn. Linux clears it here too. (Left out once, cm5gl26: the firmware itself stopped in an
           exception soon after a program's first job, twice in eleven runs.) */
        gpu_set(GPU_CORE + PTB_BPOS, 0);
        if (le(a + 28, 4)) {    /* the memory the binner starts with */
            gpu_set(GPU_CORE + CLE_CT0QMA, le(a + 28, 4));
            gpu_set(GPU_CORE + CLE_CT0QMS, le(a + 32, 4));
        }
        if (le(a + 36, 4))      /* where it keeps the state of the tiles */
            gpu_set(GPU_CORE + CLE_CT0QTS, le(a + 36, 4) | 2);
        gpu_set(GPU_CORE + CLE_CT0QBA, bin);
#if USER_HOST_TRACE
        kprintf(" binner");
#endif
        gpu_set(GPU_CORE + CLE_CT0QEA, bin_end);    /* writing the end starts it */
#if USER_HOST_TRACE
        kprintf(" started");
#endif
        user_host_stage = 3;
        for (end = gpu_now() + 2 * gpu.hz; ; ) {
            irq = gpu_reg(GPU_CORE + INT_STS);
            if (gpu_faults() || (irq & 0x30) || gpu_now() > end)
                goto failed;
            if (irq & 2)        /* the lists of all tiles are written */
                break;
            if (irq & 4) {      /* out of memory: 256 KiB more, as Linux gives, kept until the picture is drawn */
                const int more = spills < 64 ? buffer_new(0x40000) : -1;
                uint32_t where = 0, size = 0x40000;

                if (more >= 0) {
                    user.buffer[more].job = next;
                    spill[spills++] = more;
                    gpu.spills++;
                    where = user.buffer[more].gpu;
                } else {
                    /* Nothing more to give. A binner left waiting for memory never ends, and no later job starts.
                       So it gets a piece it has already: its lists are rubbish from here on and the picture is
                       not drawn. */
                    starved = 1;
                    if (spills)
                        where = user.buffer[spill[spills - 1]].gpu;
                    else
                        where = le(a + 28, 4), size = le(a + 32, 4);
                    if (!where || !size)
                        goto failed;
                }
                gpu_set(GPU_CORE + INT_CLR, 4);
                gpu_set(GPU_CORE + PTB_BPOA, where);
                gpu_set(GPU_CORE + PTB_BPOS, size);
            }
        }
    }
    if (starved) {
        while (spills)
            user.buffer[spill[--spills]].free = 1;
        gpu_set(GPU_CORE + INT_CLR, ~1u);
        gpu.started = next;
        kprintf("[USER] V3D: job %d not drawn: no memory left for its lists of tiles (%08x-%08x)\n", gpu.jobs, bin, bin_end);
        return -ENOMEM;
    }
#if USER_HOST_TRACE
    kprintf(" lists written (%d more)", spills);
#endif
    user_host_stage = 1;
    user.bin_ticks += gpu_now() - from;
    gpu.started = next;
    while (gpu.renders == RENDERS)      /* no room: until the oldest is drawn */
        if (gpu_step(1)) {
            while (spills)
                user.buffer[spill[--spills]].free = 1;
            return -EIO;
        }
    r = &gpu.render[gpu.renders++];
    r->number = next;
    r->tried = 0;
    for (int i = 0; i < 4; i++)
        r->lists[i] = lists[i];
    for (r->holds = 0; r->holds < spills; r->holds++)
        r->held[r->holds] = spill[r->holds];
    return gpu_step(0) ? -EIO : 0;

failed:
    while (spills)
        user.buffer[spill[--spills]].free = 1;
    gpu.started = next;
    gpu_failed(stage, irq, lists);      /* this job is not drawn; the pictures that wait are */
    if (gpu.state == 1)
        gpu_step(0);
    return -EIO;
}
#endif

/*
    What Mesa's V3D driver asks of the kernel's DRM driver, for the device node 226:128 of the archive.
    Without a GPU (QEMU) a submitted job is counted and dropped.
    Not there: the texture formatting unit, compute jobs, CPU jobs, performance counters, sharing of buffers.
*/
static int64_t v3d(uint64_t command, uint64_t argument, int file)
{
    /* UIFCFG, HUB_IDENT1..3, CORE0_IDENT0..2 of a V3D 7.1, then: TFU, CSD, cache flush, perfmon, multisync, CPU queue */
    static const uint32_t param[] = { 0x00000045, 0x00081117, 0x00001900, 0x00000700, 0x07443356, 0x81001441, 0xc0078101,
                                      0, 0, 1, 0, 0, 0 };
    const unsigned size = (command >> 16) & 0x3fff;
    uint8_t *a = at(argument, size);
    uint64_t handle;

    if (((command >> 8) & 0xff) != 'd')
        return -ENOTTY;
    if (!a || size < 8)
        return a ? -EINVAL : -EFAULT;
    switch (command & 0xff) {
        case 0x00:  /* VERSION */
            if (size < 64)
                return -EINVAL;
            put_le(a, 1, 4); put_le(a + 4, 0, 4); put_le(a + 8, 0, 4);
            put_text(a, 16, "v3d"); put_text(a, 32, "20180419"); put_text(a, 48, "Broadcom V3D graphics");
            return 0;
        case 0x0c:  /* GET_CAP: sync objects are there; buffers can be handed on (PRIME, 5: Mesa's GBM makes no
                       buffers of its own kind without that, and nothing here asks for the handing on itself) */
            if (size < 16)
                return -EINVAL;
            put_le(a + 8, le(a, 8) == 0x13 ? 1 : le(a, 8) == 5 ? 3 : 0, 8);
            return 0;
        case 0xbf:  /* SYNCOBJ_CREATE */
            put_le(a, ++user.syncs, 4);
            return 0;
        case 0x09:  /* GEM_CLOSE */
            handle = le(a, 4);
            if (handle - 1 >= user.buffers || user.buffer[handle - 1].free)
                return -EINVAL;
            user.buffer[handle - 1].free = 1;
            return 0;
        case 0xc1: {    /* SYNCOBJ_HANDLE_TO_FD: a descriptor that is always ready, as every job is done by then */
            const int fd = size < 16 ? -EINVAL : open_fd(file);

            if (fd < 0)
                return fd;
            put_le(a + 8, fd, 4);
            return 0;
        }
        case 0xc2:  /* SYNCOBJ_FD_TO_HANDLE */
            put_le(a, ++user.syncs, 4);
            return 0;
        case 0xc0: case 0xc4: case 0xc5:  /* SYNCOBJ_DESTROY, _RESET, _SIGNAL */
            return 0;
        case 0xc3:  /* SYNCOBJ_WAIT */
        case 0x41:  /* WAIT_BO: handle, pad, nanoseconds to wait. With none: only asked whether the buffer is in use */
#if USER_BO_MB
            gpu_step(0);
            if ((command & 0xff) == 0x41 && size >= 16) {       /* only a picture that uses this buffer is waited for */
                handle = le(a, 4);
                if (handle - 1 >= user.buffers || !gpu_busy(handle - 1))
                    return 0;
                if (!le(a + 8, 8))
                    return -ETIME;
            }
            return gpu_idle() ? -EIO : 0;
#else
            return 0;
#endif
        case 0x40:  /* SUBMIT_CL */
            if (size < 16)
                return -EINVAL;
            if (!user.submits++)
                kprintf("[USER] V3D: first job, binning list %d bytes, render list %d bytes\n",
                        (int)(le(a + 4, 4) - le(a, 4)), (int)(le(a + 12, 4) - le(a + 8, 4)));
#if USER_BO_MB
            {
                const int result = size < 40 ? -EINVAL : gpu_submit(a);

                return result;
            }
#else
            return 0;
#endif
        case 0x42: {    /* CREATE_BO: size, flags, handle out, GPU address out */
            const uint64_t length = (le(a, 4) + 0xfff) & ~0xfffull;
            const int new = size < 16 || !length ? -1 : buffer_new(length);

            if (new < 0)
                return size < 16 ? -EINVAL : -ENOMEM;
            put_le(a + 8, new + 1, 4);
            put_le(a + 12, user.buffer[new].gpu, 4);
            return 0;
        }
        case 0x43:  /* MMAP_BO: what to hand to mmap as the offset */
        case 0x45:  /* GET_BO_OFFSET: the GPU address */
            handle = le(a, 4);
            if (handle - 1 >= user.buffers || user.buffer[handle - 1].free || size < 16)
                return -EINVAL;
            if ((command & 0xff) == 0x43)
                put_le(a + 8, handle << 12, 8);
            else
                put_le(a + 4, user.buffer[handle - 1].gpu, 4);
            return 0;
#if USER_SHOW
        case 0x7e:      /* not one of Linux's: the size of the surface a picture can be shown on, width then height */
            if (size < 8)
                return -EINVAL;
            if (!pi5_rtg_size())
                return -ENODEV;
            put_le(a, pi5_rtg_size() >> 16, 4);
            put_le(a + 4, pi5_rtg_size() & 0xffff, 4);
            return 0;
        case 0x7f: {    /* not one of Linux's: the picture in a buffer goes to the screen (gpu_show) */
            /* handle, bytes from row to row, width, height, x, y, bits: 1 the rows run from the bottom, 2 not
               before the jobs given so far are drawn (the call does not wait for that), 4 in the middle of the
               whole surface instead of at x, y of the guest's screen, 8 nothing is shown and the guest has its
               screen back */
            const uint32_t stride = le(a + 4, 4), width = le(a + 8, 4), height = le(a + 12, 4), bits = size < 28 ? 0 : le(a + 24, 4);
            uint32_t pitch;

            handle = le(a, 4);
            if (size < 28)
                return -EINVAL;
            if (bits & 8) {
                gpu.show.on = 0;
                pi5_rtg_hole_off();
                return 0;
            }
            /* A picture that still waits goes to the screen first: the program is held to what the GPU draws,
               and no picture is dropped for a newer one that then waits in its turn. */
            while (gpu.show.on && gpu.state == 1)
                gpu_step(1);
            gpu_step(0);
            if (!(bits & 2) && gpu_idle())
                return -EIO;
            if (gpu.done == gpu.started)
                return gpu_show(handle, stride, width, height, le(a + 16, 4), le(a + 20, 4), bits);
            if (handle - 1 >= user.buffers || user.buffer[handle - 1].free || !width || !height || width > 4096 || height > 4096 ||
                stride < width * 4 || (uint64_t)stride * height > user.buffer[handle - 1].size)
                return -EINVAL;
            if (!(bits & 4 ? pi5_rtg_whole(width, height, &pitch) : pi5_rtg_hole(le(a + 16, 4), le(a + 20, 4), width, height, &pitch)))
                return -ENODEV;
            gpu.show.on = 1, gpu.show.after = gpu.started, gpu.show.handle = handle, gpu.show.stride = stride;
            gpu.show.width = width, gpu.show.height = height, gpu.show.x = le(a + 16, 4), gpu.show.y = le(a + 20, 4), gpu.show.bits = bits;
            return 0;
        }
#endif
        case 0x44:  /* GET_PARAM */
            if (size < 16)
                return -EINVAL;
#if USER_BO_MB
            if (gpu.state == 1 && le(a, 4) < 7) {   /* what this GPU says of itself */
                static const uint64_t where[] = { GPU_HUB + 4, GPU_HUB + 12, GPU_HUB + 16, GPU_HUB + 20, GPU_CORE, GPU_CORE + 4, GPU_CORE + 8 };

                put_le(a + 8, gpu_reg(where[le(a, 4)]), 8);
                return 0;
            }
#endif
            put_le(a + 8, le(a, 4) < sizeof(param) / sizeof(*param) ? param[le(a, 4)] : 0, 8);
            return 0;
    }
    {   /* said once for each call in a row: Mesa asks for the TFU at every picture read back, and falls back to drawing */
        static uint64_t said;

        if (said != command)
            kprintf("[USER] V3D: call %x is not there\n", (unsigned)command);
        said = command;
    }
    return -EINVAL;
}

/* ---- files that are written: a layer over the archive, in the program's block, gone with the run ---- */

/* Room for a written file's bytes: from below the program's mappings, never handed out before (zero), never given
   back. NULL when the run's share is used up. */
static uint8_t *written(uint64_t length)
{
    uint8_t *room;

    length = (length + 0xfff) & ~0xfffull;
    if (length > ((uint64_t)WRITTEN_MB << 20) - user.written || user.map - length < user.brk || !(room = at(user.map - length, length)))
        return NULL;
    user.written += length;
    user.map -= length;
    return room;
}

/* Is the name inside the directory that is kept between runs */
static int saved(const char *name)
{
    const char *dir = user.saves ? user.file[user.saves].name : NULL;
    const int length = dir ? strlen(dir) : 0;

    return dir && same(name, dir, length) && name[length] == '/';
}

static void changed(const struct file *f)
{
    if (saved(f->name))
        user.saves_changed = 1;
}

/* A new entry for a name of the table's form that names nothing yet: its index, or -errno */
static int add(const char *name, char type)
{
    const int length = strlen(name);
    const char *own;
    int slash = length, parent, slot;

    while (slash > 0 && name[slash] != '/') slash--;
    parent = lookup(name, slash);
    if (!length || parent < 0 || user.file[parent].type != '5')
        return parent < 0 || !length ? -ENOENT : -ENOTDIR;
    if (lookup(name, length) >= 0)
        return -EEXIST;
    for (slot = 1; slot < user.files; slot++) {     /* a removed entry that no descriptor is left on is used again */
        int fd = 3;

        while (fd < FDS && user.fd[fd].file != slot + 1) fd++;
        if (!user.file[slot].type && fd == FDS)
            break;
    }
    /* ponytail: names are never given back (16 bytes a rename: 4000 of them in a run); a free list if a game needs more */
    if (slot == FILES || !(own = keep(name, length, "", 0)))
        return -ENOSPC;
    user.file[slot] = (struct file){ .name = own, .type = type };
    changed(&user.file[slot]);
    if (slot == user.files)
        user.files++;
    return slot;
}

/* The name a call gives for something to be made or renamed to, in the table's form; 0 if it has none */
static int new_name(uint64_t dirfd, uint64_t path, char *name)
{
    const char *text = text_at(path);
    const struct file *dir = (int)dirfd == -100 ? &user.file[0] : file_of(dirfd);

    return text && dir && user.files && name_of(dir->name, text, name) && name[0];
}

/* Bytes into a file at an offset (from NULL: zeros), the file made longer as needed. The first change after an
   opening for writing moves the file to new room: what it was stays for an export.
   ponytail: room that a file leaves is not used again in the run (WRITTEN_MB in all); a free list if a game rewrites
   big files often. */
static int64_t store(struct file *f, uint64_t offset, const uint8_t *from, uint64_t length)
{
    const uint64_t end = offset + length;

    if (end < offset || f->type != '0')
        return -EINVAL;
    if (!f->room || f->data == f->kept || end > f->room) {  /* the archive's bytes, the kept ones, or too few */
        const uint64_t most = end > f->size ? end : f->size;
        const uint64_t room = (most < 2 * f->room && end > f->room ? 2 * f->room : most + 0xfff) & ~0xfffull;
        uint8_t *to = written(room ? room : 0x1000);

        if (!to)
            return -ENOSPC;
        memcpy(to, f->data, f->size);
        f->data = to;
        f->room = room ? room : 0x1000;
    }
    if (offset > f->size)       /* what a shorter time of the file left there */
        bzero((uint8_t *)f->data + f->size, offset - f->size);
    if (from)
        memcpy((uint8_t *)f->data + offset, from, length);
    else
        bzero((uint8_t *)f->data + offset, length);
    if (end > f->size)
        f->size = end;
    changed(f);
    return length;
}

/* One more descriptor writes the file: what it is now is kept until the last of them is closed */
static void writer(struct file *f, int made)
{
    if (!f->writers++) {
        f->kept = f->data;
        f->kept_size = made ? NOT_THERE : f->size;
    }
}

static void closed(int fd)
{
    struct file *f = file_of(fd);

    if (f && (user.fd[fd].mode & 3) && f->writers && !--f->writers)
        f->kept = NULL;
    user.fd[fd].file = 0;
}

static int has_inside(const struct file *dir)
{
    const int length = strlen(dir->name);

    for (int i = 1; i < user.files; i++)
        if (user.file[i].type && same(user.file[i].name, dir->name, length) && user.file[i].name[length] == '/')
            return 1;
    return 0;
}

/* ---- the saves (user_saves.h): one directory, in from the platform's archive, out to it ---- */
struct user_saves *user_host_saves;
static volatile uint32_t saves_asked;       /* a checkpoint is asked for */

void user_host_saves_checkpoint(void)
{
    __atomic_store_n(&saves_asked, 1, __ATOMIC_SEQ_CST);
}

/* An entry's name as the saves archive has it, taken from the kept directory, into name: 0 if it is not a name inside
   that directory (a slash in front, a ".." part, a colon: a device's name on the other side; nothing) or does not fit */
static int saves_name(const uint8_t *h, char *name)
{
    char given[PATH];
    int n = length_to(h + 345, 155);

    memcpy(given, h + 345, n);
    if (n)
        given[n++] = '/';
    memcpy(given + n, h, length_to(h, 100));
    given[n += length_to(h, 100)] = 0;
    if (!n || given[0] == '/')
        return 0;
    for (int i = 0; i < n; i++) {
        if (given[i] == ':' || (uint8_t)given[i] < ' ')
            return 0;
        if ((!i || given[i - 1] == '/') && given[i] == '.' && given[i + 1] == '.' && (given[i + 2] == '/' || !given[i + 2]))
            return 0;
    }
    return name_of(user.file[user.saves].name, given, name) && strlen(name) > strlen(user.file[user.saves].name);
}

/* The platform's archive into the kept directory: USER_SAVES_OK, or why not. All of it is looked at before the first
   entry is taken. */
static int saves_in(const struct user_saves *s)
{
    const uint8_t *tar = s->buffer;
    const uint32_t size = s->size;
    char name[PATH];

    if (!size)
        return USER_SAVES_OK;
    if (!tar || size > s->capacity || (size & 511) || user_saves_crc(tar, size) != s->crc)
        return USER_SAVES_BAD;
    for (int pass = 0; pass < 2; pass++) {
        for (uint32_t at = 0; at + 512 <= size && tar[at]; ) {
            const uint8_t *h = tar + at;
            const uint64_t length = octal(h + 124, 11);
            const char type = h[156] ? h[156] : '0';
            int file;

            if (!same(h + 257, "ustar", 5) || length > size - at - 512 || (type != '0' && type != '5') ||
                (type == '5' && length) || !saves_name(h, name))
                return USER_SAVES_BAD;
            if (pass) {
                /* directories on the way first, then the entry itself; a file the program's archive has there is replaced */
                for (int i = strlen(user.file[user.saves].name) + 1; name[i]; i++)
                    if (name[i] == '/') {
                        name[i] = 0;
                        file = lookup(name, i);
                        if (file < 0 ? add(name, '5') < 0 : user.file[file].type != '5')
                            return file < 0 ? USER_SAVES_FULL : USER_SAVES_BAD;
                        name[i] = '/';
                    }
                file = lookup(name, strlen(name));
                if (file < 0)
                    file = add(name, type);
                if (file < 0 || user.file[file].type != type)
                    return file < 0 ? USER_SAVES_FULL : USER_SAVES_BAD;
                if (type == '0') {
                    user.file[file].size = 0;
                    if (length && store(&user.file[file], 0, h + 512, length) < 0)
                        return USER_SAVES_FULL;
                }
            }
            at += 512 + ((length + 511) & ~511ull);
        }
    }
    return USER_SAVES_OK;
}

/* One header of the saves archive: name from the kept directory. 0 if ustar has no place for the name. */
static int saves_header(uint8_t *h, const char *name, char type, uint64_t size)
{
    const int length = strlen(name);
    uint32_t sum = 8 * ' ';
    int cut = 0;

    if (length > 100) {     /* the front of a long name goes into a field of its own, cut at a slash */
        for (cut = length - 101; cut < length && name[cut] != '/'; cut++) ;
        if (cut >= length || cut > 155 || !cut)
            return 0;
    }
    for (int i = 0; i < length; i++)
        if (name[i] == ':' || (uint8_t)name[i] < ' ')
            return 0;
    if (!h)
        return 1;
    bzero(h, 512);
    memcpy(h, name + (cut ? cut + 1 : 0), length - (cut ? cut + 1 : 0));
    memcpy(h + 345, name, cut);
    memcpy(h + 100, type == '5' ? "0000755" : "0000644", 7);
    memcpy(h + 108, "0000000", 7);
    memcpy(h + 116, "0000000", 7);
    for (int d = 0; d < 11; d++)
        h[124 + d] = '0' + ((size >> (3 * (10 - d))) & 7);
    memcpy(h + 136, "00000000000", 11);
    h[156] = type;
    memcpy(h + 257, "ustar", 6);
    h[263] = h[264] = '0';
    for (int b = 0; b < 512; b++)
        sum += h[b];
    for (int d = 0; d < 6; d++)
        h[148 + d] = '0' + ((sum >> (3 * (5 - d))) & 7);
    h[155] = ' ';
    return 1;
}

/* The kept directory into the platform's archive, if something in it changed. A file open for writing goes as it was
   when it was opened. If it does not fit, the buffer stays as it was. */
static void saves_out(void)
{
    struct user_saves *s = user_host_saves;
    const int dir = user.saves ? strlen(user.file[user.saves].name) + 1 : 0;
    uint8_t *tar = s ? s->buffer : NULL;
    uint64_t total = 0;
    int error = USER_SAVES_OK;

    if (!s || !tar || !user.saves || user.saves_off || !user.saves_changed)
        return;
    for (int pass = 0; pass < 2 && !error; pass++) {
        uint64_t at = 0;
        int left = 1;

        for (int depth = 0; left; depth++) {    /* directories before what is in them */
            left = 0;
            for (int i = 1; i < user.files; i++) {
                const struct file *f = &user.file[i];
                const char *name = f->name + dir;
                const uint8_t *data = f->writers ? f->kept : f->data;
                const uint64_t size = f->type == '5' ? 0 : f->writers ? f->kept_size : f->size;
                int slashes = 0;

                if ((f->type != '0' && f->type != '5') || !saved(f->name) || size == NOT_THERE)
                    continue;
                for (const char *p = name; *p; p++)
                    slashes += *p == '/';
                left |= slashes > depth;
                if (slashes != depth)
                    continue;
                if (!saves_header(pass ? tar + at : NULL, name, f->type, size))
                    error = USER_SAVES_BAD;
                else if (pass) {
                    memcpy(tar + at + 512, data, size);
                    bzero(tar + at + 512 + size, -size & 511);
                }
                at += 512 + ((size + 511) & ~511ull);
            }
        }
        if (!pass) {
            total = at + 1024;
            if (total > s->capacity)
                error = USER_SAVES_FULL;
            if (!error)
                __atomic_store_n(&s->state, USER_SAVES_EXPORTING, __ATOMIC_SEQ_CST);
        } else
            bzero(tar + at, 1024);
    }
    if (error) {    /* nothing was written */
        s->error = error;
        __atomic_store_n(&s->state, USER_SAVES_ERROR, __ATOMIC_SEQ_CST);
        return;
    }
    s->size = total;
    s->crc = user_saves_crc(tar, total);
    s->session = held.running;
    s->error = USER_SAVES_OK;
    __atomic_store_n(&s->generation, s->generation + 1, __ATOMIC_SEQ_CST);
    __atomic_store_n(&s->state, USER_SAVES_EXPORTED, __ATOMIC_SEQ_CST);
    user.saves_changed = 0;
}

/* ---- the play device (user_play.h): an emulator's pictures and sound, checked and handed to the platform ---- */
const struct user_play *user_host_play;

static int64_t play(uint64_t command, uint64_t address)
{
    const uint8_t *a = at(address, command == PLAY_INPUT ? sizeof(struct play_input) :
                          command == PLAY_INPUT2 ? sizeof(struct play_input2) : command == PLAY_SAVES ? 1 : 24);

    if (!a)
        return -EFAULT;
    if (command == PLAY_SAVES) {    /* the directory kept between runs: what the platform has for it is put there */
        const char *text = text_at(address);
        const int file = text ? find("", text, 1) : -1;
        struct user_saves *s = user_host_saves;

        if (file <= 0 || user.file[file].type != '5' || user.saves)
            return file <= 0 ? -ENOENT : user.saves ? -EEXIST : -ENOTDIR;
        user.saves = file;
        if (!s)
            return 0;
        s->error = saves_in(s);
        user.saves_changed = 0;
        user.saves_off = s->error != USER_SAVES_OK;
        __atomic_store_n(&s->state, user.saves_off ? USER_SAVES_ERROR : USER_SAVES_IMPORTED, __ATOMIC_SEQ_CST);
        return user.saves_off ? -EIO : 0;
    }
    if (command == PLAY_INPUT || command == PLAY_INPUT2) {   /* one look at the controllers for either */
        struct play_input2 all = { .zero = { 0 } };
        struct play_input *input = &all.first;
        uint8_t *to = (uint8_t *)a;

        if (user_host_play && user_host_play->input2) {
            user_host_play->input2(&all);
            input->stick[0] = all.pad[0] & 0x3f, input->stick[1] = all.pad[1] & 0x3f;
        }
        else if (user_host_play && user_host_play->input) {
            user_host_play->input(input);
            all.pad[0] = input->stick[0] & 0x3f, all.pad[1] = input->stick[1] & 0x3f;
        }
        if (input->keys > PLAY_KEYS)
            input->keys = PLAY_KEYS;
        to[0] = input->stick[0], to[1] = input->stick[1], to[2] = input->buttons, to[3] = input->keys;
        put_le(to + 4, (uint16_t)input->x, 2);
        put_le(to + 6, (uint16_t)input->y, 2);
        for (int i = 0; i < PLAY_KEYS; i++)
            to[8 + i] = input->key[i];
        if (command == PLAY_INPUT2) {
            put_le(to + 32, all.pad[0], 2);
            put_le(to + 34, all.pad[1], 2);
            to[36] = all.kind[0], to[37] = all.kind[1];
            bzero(to + 38, 10);
        }
        return 0;
    }
    if (command == PLAY_PICTURE) {
        const uint32_t width = le(a + 8, 4), height = le(a + 12, 4), pitch = le(a + 16, 4), format = le(a + 20, 4);
        const void *pixels = at(le(a, 8), (uint64_t)pitch * height);

        if (!pixels || !width || !height || width > 4096 || height > 4096 || format > PLAY_RGB565 ||
            pitch < width * (format == PLAY_XRGB8888 ? 4 : 2))
            return -EINVAL;
        return user_host_play && user_host_play->picture ? user_host_play->picture(pixels, width, height, pitch, format) : 0;
    }
    if (command == PLAY_SOUND) {
        const uint32_t frames = le(a + 8, 4), rate = le(a + 12, 4);
        const void *samples = at(le(a, 8), (uint64_t)frames * 4);

        if (!samples)
            return -EINVAL;
        return user_host_play && user_host_play->sound ? user_host_play->sound(samples, frames, rate) : (int)frames;
    }
    return -EINVAL;
}

/* What every entry from the program does first, a system call or an interrupt: 1 if the program was told to end */
static int heard(void)
{
    uint64_t now;

    __asm__ volatile("mrs %0, CNTPCT_EL0":"=r"(now));
    if (now - user.left > user.gap)
        user.gap = now - user.left;
    if (!TOLD_TO_END)
        return 0;
    user.reason = USER_STOPPED;
    leave(-2);
    return 1;
}

/* And a system call after that: 1 if the program has to end.
   The core's other work (the guest's screen, its network) four thousand times a second at most: a program that
   makes system calls all the time would otherwise spend a good part of its time there (measured: 18 %). */
static int service(void)
{
    uint64_t before, after;

    if (heard())
        return 1;
    if (saves_asked && __atomic_exchange_n(&saves_asked, 0, __ATOMIC_SEQ_CST))
        saves_out();
    __asm__ volatile("mrs %0, CNTPCT_EL0":"=r"(before));
    if (before >= user.tick_due) {
        uint64_t hz;

        __asm__ volatile("mrs %0, CNTFRQ_EL0":"=r"(hz));
        user_host_stage = 2;
        if (user_host_tick && user_host_tick()) {
            kprintf("[USER] the program is stopped: its core has other work\n");
            user.reason = USER_STOPPED;
            leave(-2);
            return 1;
        }
        user_host_stage = 1;
        __asm__ volatile("mrs %0, CNTPCT_EL0":"=r"(after));
        user.tick_ticks += after - before;
        user.tick_due = after + hz / 4000;
    }
    return 0;
}

static int64_t system_call(uint64_t *x)
{
    struct file *f;
    int file;

    user.calls++;
    user_host_mark = (uint32_t)user.calls << 12 | (x[8] & 0xfff);
    if (service())
        return 0;
#if USER_BO_MB
    if (gpu.renders || gpu.show.on)     /* pictures move on: the next is started, one that waited goes to the screen */
        gpu_step(0);
#endif
    switch (x[8]) {
        case 64:    /* write */
        case 66: {  /* writev */
            int64_t total = 0;

            f = file_of(x[0]);
            if ((uint32_t)x[0] != 1 && (uint32_t)x[0] != 2 && (!f || f->type != '0' || !(user.fd[(uint32_t)x[0]].mode & 3)))
                return -EBADF;
            for (uint64_t i = 0; i < (x[8] == 64 ? 1 : x[2]); i++) {
                const uint8_t *v = x[8] == 64 ? NULL : at(x[1] + 16 * i, 16);
                const uint64_t length = v ? le(v + 8, 8) : x[2];
                const uint8_t *text = at(v ? le(v, 8) : x[1], length);

                if (!text || (x[8] == 66 && !v))
                    return -EFAULT;
                if (f) {
                    const int fd = (uint32_t)x[0];
                    const int64_t done = store(f, user.fd[fd].mode & 4 ? f->size : user.fd[fd].at, text, length);

                    if (done < 0)
                        return total ? total : done;
                    user.fd[fd].at = (user.fd[fd].mode & 4 ? f->size : user.fd[fd].at + length);
                } else
                    console(text, length);
                total += length;
            }
            return total;
        }
        case 68: {  /* pwrite64 */
            const uint8_t *from = at(x[1], x[2]);

            if (!(f = file_of(x[0])) || f->type != '0' || !(user.fd[(uint32_t)x[0]].mode & 3))
                return -EBADF;
            return from ? store(f, x[3], from, x[2]) : -EFAULT;
        }
        case 46:    /* ftruncate */
            if (!(f = file_of(x[0])) || f->type != '0' || !(user.fd[(uint32_t)x[0]].mode & 3))
                return -EBADF;
            if (x[1] > f->size)
                return store(f, f->size, NULL, x[1] - f->size) < 0 ? -ENOSPC : 0;
            f->size = x[1];
            changed(f);
            return 0;
        case 34: {  /* mkdirat */
            char name[PATH];

            if (!new_name(x[0], x[1], name))
                return -ENOENT;
            file = add(name, '5');
            return file < 0 ? file : 0;
        }
        case 35:    /* unlinkat; with AT_REMOVEDIR a directory, which has to be empty */
            file = named(x[0], x[1], 0);
            if (file <= 0)
                return file < 0 ? -ENOENT : -EPERM;
            f = &user.file[file];
            if (f->type == '3' || (f->type == '5') != !!(x[2] & 0x200))
                return f->type == '3' ? -EPERM : f->type == '5' ? -EISDIR : -ENOTDIR;
            if (f->type == '5' && (has_inside(f) || file == user.saves))
                return -ENOTEMPTY;
            changed(f);
            f->type = 0;        /* a descriptor still open on it reads nothing more */
            return 0;
        case 38: case 276: {    /* renameat, renameat2: the entry gets the new name, and what is inside a directory with it */
            char name[PATH];
            int over, old, parent, slash;

            file = named(x[0], x[1], 0);
            if (file <= 0 || !new_name(x[2], x[3], name))
                return -ENOENT;
            f = &user.file[file];
            old = strlen(f->name);
            for (slash = strlen(name); slash > 0 && name[slash] != '/'; slash--) ;
            parent = lookup(name, slash);
            if (parent < 0 || user.file[parent].type != '5')
                return parent < 0 ? -ENOENT : -ENOTDIR;
            if (f->type == '3' || file == user.saves || (same(name, f->name, old) && name[old] == '/'))
                return f->type == '3' || file == user.saves ? -EPERM : -EINVAL;     /* not into itself */
            over = lookup(name, strlen(name));
            if (over == file)
                return 0;
            if (over >= 0 && ((user.file[over].type == '5') != (f->type == '5') || user.file[over].type == '3' || over == user.saves))
                return user.file[over].type == '5' ? -EISDIR : -ENOTDIR;
            if (over >= 0 && user.file[over].type == '5' && has_inside(&user.file[over]))
                return -ENOTEMPTY;
            /* the names first: if they do not fit, nothing has changed */
            for (int i = 1, first = 1; i < user.files; i++) {
                struct file *e = &user.file[i];
                const char *own;

                if (!e->type || !same(e->name, f->name, old) || (e->name[old] && e->name[old] != '/') || (e != f && f->type != '5'))
                    continue;
                if (first) {    /* how much all of them need */
                    unsigned need = 0;

                    for (int k = 1; k < user.files; k++)
                        if (user.file[k].type && same(user.file[k].name, f->name, old) && (!user.file[k].name[old] || user.file[k].name[old] == '/'))
                            need += strlen(name) + strlen(user.file[k].name) - old + 1;
                    if (need > sizeof(user.names) - user.names_used)
                        return -ENOSPC;
                    first = 0;
                    if (over >= 0) {
                        changed(&user.file[over]);
                        user.file[over].type = 0;
                    }
                    changed(f);
                }
                if (e == f)
                    continue;       /* last: the others are found by its old name */
                own = keep(name, strlen(name), e->name + old + 1, strlen(e->name + old + 1));
                e->name = own;
            }
            f->name = keep(name, strlen(name), "", 0);
            changed(f);
            return 0;
        }
        case 82: case 83:               /* fsync, fdatasync: there is no disk */
        case 52: case 53: case 54: case 55: case 88:    /* modes, owners, times: not kept */
            return 0;
        case 93: case 94:   /* exit, exit_group */
            leave((int)x[0]);
            return 0;
        case 214:   /* brk. What the break gives back is clear when it comes again, as on Linux: the C library's
                       calloc counts on it and does not clear memory that is new from the break. */
            if (x[0] >= user.brk_min && x[0] <= user.map) {
                const uint64_t from = (x[0] + 0xfff) & ~0xfffull;

                if (from < user.brk)
                    clear(from, user.brk - from);
                user.brk = x[0];
            }
            if (user.brk > user.brk_most)
                user.brk_most = user.brk;
            return user.brk;
        case 222:   /* mmap */
            return map(x);
        case 215: case 226: case 233:   /* munmap, mprotect, madvise */
            return 0;

        case 56: {  /* openat: O_CREAT 0100, O_EXCL 0200, O_TRUNC 01000, O_APPEND 02000 */
            const int mode = x[2] & 3;
            int made = 0, fd;

            file = named(x[0], x[1], 1);
            if (file >= 0 && (x[2] & 0300) == 0300)
                return -EEXIST;
            if (file < 0 && (x[2] & 0100)) {
                char name[PATH];

                if (!new_name(x[0], x[1], name))
                    return -ENOENT;
                file = add(name, '0');
                if (file < 0)
                    return file;
                made = 1;
            }
            if (file < 0)
                return -ENOENT;
            f = &user.file[file];
            if (mode && f->type == '5')
                return -EISDIR;
            fd = open_fd(file);
            if (fd < 0 || f->type != '0')
                return fd;
            user.fd[fd].mode = mode | (x[2] & 02000 ? 4 : 0);
            if (mode) {
                writer(f, made);
                if ((x[2] & 01000) && f->size) {
                    f->size = 0;
                    changed(f);
                }
            }
            return fd;
        }
        case 57:    /* close */
            if ((uint32_t)x[0] >= 3 && (uint32_t)x[0] < FDS)
                closed((uint32_t)x[0]);
            return 0;
        case 25:    /* fcntl: a copy of the descriptor (F_DUPFD, F_DUPFD_CLOEXEC), everything else is taken as done */
            if (x[1] != 0 && x[1] != 1030)
                return 0;
            if (!(f = file_of(x[0])))
                return -EBADF;
            file = open_fd(f - user.file);
            if (file >= 0) {
                user.fd[file].at = user.fd[x[0]].at;
                user.fd[file].mode = user.fd[x[0]].mode;
                if (user.fd[file].mode & 3)
                    writer(f, 0);
            }
            return file;
        case 63:    /* read */
        case 67: {  /* pread64 */
            uint8_t *to = at(x[1], x[2]);
            uint64_t n;

            if (!(f = file_of(x[0])))
                return x[0] < 3 ? 0 : -EBADF;
            if (!to)
                return -EFAULT;
            n = copy(f, x[8] == 63 ? user.fd[x[0]].at : x[3], to, x[2]);
            if (x[8] == 63)
                user.fd[x[0]].at += n;
            return n;
        }
        case 62:    /* lseek */
            if (!(f = file_of(x[0])))
                return -EBADF;
            return user.fd[x[0]].at = x[2] == 0 ? x[1] : x[2] == 1 ? user.fd[x[0]].at + x[1] : f->size + x[1];
        case 80:    /* fstat */
            if (x[0] >= FDS || !user.fd[x[0]].file)
                return -EBADF;
            return put_stat(x[1], file_of(x[0]));
        case 79:    /* newfstatat; with an empty path it is the descriptor itself */
            if ((x[3] & 0x1000) && text_at(x[1]) && !*text_at(x[1]))
                return x[0] < FDS && user.fd[x[0]].file ? put_stat(x[2], file_of(x[0])) : -EBADF;
            file = named(x[0], x[1], !(x[3] & 0x100));
            return file < 0 ? -ENOENT : put_stat(x[2], &user.file[file]);
        case 48:    /* faccessat */
            return named(x[0], x[1], 1) < 0 ? -ENOENT : 0;
        case 78: {  /* readlinkat */
            uint64_t length;
            uint8_t *to;

            file = named(x[0], x[1], 0);
            if (file < 0 || user.file[file].type != '2')
                return file < 0 ? -ENOENT : -EINVAL;
            length = strlen(user.file[file].link);
            if (length > x[3])
                length = x[3];
            if (!(to = at(x[2], length)))
                return -EFAULT;
            memcpy(to, user.file[file].link, length);
            return length;
        }
        case 61: {  /* getdents64: the files right inside the directory, the descriptor's place counts them */
            uint64_t used = 0;
            unsigned dir;

            if (!(f = file_of(x[0])) || f->type != '5')
                return f ? -ENOTDIR : -EBADF;
            dir = strlen(f->name);
            for (int i = user.fd[x[0]].at; i < user.files; i++, user.fd[x[0]].at++) {
                const struct file *e = &user.file[i];
                const char *tail;
                unsigned length, record;
                uint8_t *to;

                if (!e->type || !e->name[0] || strlen(e->name) <= dir || !same(e->name, f->name, dir) || (dir && e->name[dir] != '/'))
                    continue;
                tail = e->name + dir + (dir ? 1 : 0);
                length = strlen(tail);
                record = (19 + length + 1 + 7) & ~7u;
                if (has_slash(tail))
                    continue;       /* deeper than this directory */
                if (used + record > x[2])
                    break;
                if (!(to = at(x[1] + used, record)))
                    return -EFAULT;
                bzero(to, record);
                put_le(to, i + 1, 8);
                put_le(to + 8, i + 1, 8);
                put_le(to + 16, record, 2);
                to[18] = e->type == '5' ? 4 : e->type == '2' ? 10 : e->type == '3' ? 2 : 8;
                memcpy(to + 19, tail, length);
                used += record;
            }
            return used;
        }
        case 17: {  /* getcwd */
            uint8_t *to = at(x[0], 2);

            if (!to || x[1] < 2)
                return -EFAULT;
            to[0] = '/', to[1] = 0;
            return 2;
        }

        case 101: case 115: {   /* nanosleep, clock_nanosleep: waits here, at most 10 ms. Limit: the core is not put to sleep. */
            const uint8_t *ts = at(x[x[8] == 101 ? 0 : 2], 16);
            uint64_t start, now, hz, ns;

            if (!ts)
                return -EFAULT;
            ns = le(ts, 8) ? 10000000 : le(ts + 8, 8) < 10000000 ? le(ts + 8, 8) : 10000000;
            __asm__ volatile("mrs %0, CNTPCT_EL0; mrs %1, CNTFRQ_EL0":"=r"(start), "=r"(hz));
            do {
                if ((user_host_tick && user_host_tick()) || TOLD_TO_END) {
                    user.reason = USER_STOPPED;
                    leave(-2);
                    break;
                }
                __asm__ volatile("yield; mrs %0, CNTPCT_EL0":"=r"(now));
            } while ((now - start) * 1000000000ull / hz < ns);
            return 0;
        }
        case 113: { /* clock_gettime: every clock is the time since the Pi started; the two of the calendar (0 and
                       5, the coarse one the C library's time() asks) have what the platform said added */
            uint8_t *ts = at(x[1], 16);
            uint64_t ticks, hz;

            if (!ts)
                return -EFAULT;
            __asm__ volatile("mrs %0, CNTPCT_EL0; mrs %1, CNTFRQ_EL0":"=r"(ticks), "=r"(hz));
            put_le(ts, ticks / hz + (x[0] == 0 || x[0] == 5 ? __atomic_load_n(&calendar, __ATOMIC_SEQ_CST) : 0), 8);
            put_le(ts + 8, (ticks % hz) * 1000000000ull / hz, 8);
            return 0;
        }
        case 160: { /* uname: the C library checks the release */
            uint8_t *u = at(x[0], 390);

            if (!u)
                return -EFAULT;
            bzero(u, 390);
            memcpy(u, "Linux", 5); memcpy(u + 65, "amipi603", 8); memcpy(u + 130, "6.6.0", 5);
            memcpy(u + 195, "#1", 2); memcpy(u + 260, "aarch64", 7);
            return 0;
        }
        case 179: { /* sysinfo: the block is all the memory there is */
            uint8_t *s = at(x[0], 112);

            if (!s)
                return -EFAULT;
            bzero(s, 112);
            put_le(s + 32, USER_SIZE, 8);
            put_le(s + 40, user.map - user.brk, 8);
            put_le(s + 104, 1, 4);
            return 0;
        }
        case 123: { /* sched_getaffinity: one processor */
            uint8_t *mask = at(x[2], 8);

            if (!mask || x[1] < 8)
                return -EINVAL;
            put_le(mask, 1, 8);
            return 8;
        }
        case 98:    /* futex: one thread, nobody to wait for and nobody to wake */
            return (x[1] & 0x7f) == 0 ? -EAGAIN : 0;
        case 96: case 172: case 178:    /* set_tid_address, getpid, gettid */
            return 1;
        case 174: case 175: case 176: case 177:     /* user and group, real and effective */
        case 134: case 135:                         /* signal handlers and masks: there are no signals */
            return 0;
        case 29:    /* ioctl: the V3D device; no file is a terminal */
            f = file_of((uint32_t)x[0]);    /* a descriptor is 32 bits; the rest of the register is not the caller's to set */
            if (f && f->type == '3' && (f->device >> 8) == PLAY_DEVICE_MAJOR)
                return play((uint32_t)x[1], x[2]);
            if (!f || f->type != '3' || (f->device >> 8) != 226)
                kprintf("[USER] ioctl %x on descriptor %x%08x: %s\n", (unsigned)x[1], (unsigned)(x[0] >> 32), (unsigned)x[0],
                        f ? "not the V3D device" : "not open");
#if USER_HOST_TRACE     /* a trial: the calls to the GPU's device from the first job on, and what they gave */
            if (f && f->type == '3' && (f->device >> 8) == 226 && ((x[1] & 0xff) == 0x40 || user.submits) && user.traced < 80) {
                int64_t result;

                kprintf("[USER] ioctl %02x:", (unsigned)(x[1] & 0xff));
                result = v3d(x[1], x[2], f - user.file);
                kprintf(" %d (irq %08x, %d waiting)\n", (int)result, gpu_reg(GPU_CORE + INT_STS), gpu.renders);
                user.traced++;
                return result;
            }
#endif
            return f && f->type == '3' && (f->device >> 8) == 226 && (user.gpu || !USER_BO_MB) ? v3d(x[1], x[2], f - user.file) : -ENOTTY;
        case 73: {  /* ppoll: every descriptor is ready for what is asked of it, once the picture being drawn is drawn */
            uint8_t *fds = at(x[0], x[1] * 8);

#if USER_BO_MB
            gpu_idle();
#endif
            if (!fds || x[1] > FDS)
                return -EFAULT;
            for (uint64_t i = 0; i < x[1]; i++)
                put_le(fds + i * 8 + 6, le(fds + i * 8 + 4, 2) & 5, 2);
            return x[1];
        }
        case 99: case 261: case 278: case 293:  /* set_robust_list, prlimit64, getrandom, rseq: the C library copes */
            return -ENOSYS;
    }
    kprintf("[USER] system call %d is not there\n", (int)x[8]);
    return -ENOSYS;
}

/* Back to the program, or into the firmware where it entered the program if the program is leaving */
static void resume(uint64_t *ctx)
{
    if (user.state == 2) {
        ctx[0] = user.code;
        __asm__ volatile("msr ELR_EL1, %0; msr SPSR_EL1, %1"::"r"((uint64_t)(uintptr_t)user_back), "r"(user_save[13]));
    }
    else {
        __asm__ volatile("mrs %0, CNTPCT_EL0":"=r"(user.left));
        __asm__ volatile("msr TTBR0_EL1, %0; isb"::"r"(user.ttbr));
    }
}

int user_host_exception(uint64_t *ctx)
{
    uint64_t esr, elr, far, core;

    __asm__ volatile("mrs %0, MPIDR_EL1":"=r"(core));
#ifdef CORE_2711
    core = direct_cpu_id(core);
#endif
    if (user.state != 1 || core != user.core)
        return 0;
    __asm__ volatile("msr TTBR0_EL1, %0; isb"::"r"(user.shared));
    __asm__ volatile("mrs %0, ESR_EL1; mrs %1, ELR_EL1; mrs %2, FAR_EL1":"=r"(esr), "=r"(elr), "=r"(far));

    if ((esr >> 26) == 0x15) {
        user_host_stage = 1;
        ctx[0] = system_call(ctx);
        user_host_stage = 0;
    }
    else if (user.pool && ((esr >> 26) == 0x24 || (esr >> 26) == 0x20) && (esr & 0x3c) == 0x04 && inside(far, 1) &&
             !user.unit[(far - USER_BASE) / USER_UNIT]) {
        /* memory on demand: a translation fault of the program where the block has no unit yet */
        user_host_stage = 1;
        user.faults++;
        unit_new((far - USER_BASE) / USER_UNIT);
        user_host_stage = 0;
    }
    else {
#ifdef CM4_MESA_PROFILE
        extern void cm4_gl_event(const char *,const uint64_t *,unsigned);
        const uint64_t fault[]={esr,elr,far,user.shown,user.map,user.brk,user.buffers};
        cm4_gl_event("GLFAULT ",fault,sizeof fault/sizeof *fault);
#endif
        kprintf("[USER] fault: ESR=%p ELR=%p FAR=%p\n", (void *)esr, (void *)elr, (void *)far);
        user.reason = USER_FAULT;
        leave(-1);
    }

    resume(ctx);
    return 1;
}

/* From the vector for interrupts of the lower level, where the platform lets programs run with interrupts on
   (user_host_irq): 1 if it was the program that was interrupted. An interrupt comes between any two instructions
   of the program: the vector keeps all of the program's registers around this call, as it does around
   user_host_exception(). Only short work is done here: the platform's own for the interrupt's source, and hearing
   the word to end. The core's other work (tick) stays with the system calls: it may wait for a disk or the GPU. */
int user_host_interrupt(uint64_t *ctx)
{
    uint64_t core;

    __asm__ volatile("mrs %0, MPIDR_EL1":"=r"(core));
#ifdef CORE_2711
    core = direct_cpu_id(core);
#endif
    if (user.state != 1 || core != user.core)
        return 0;
    __asm__ volatile("msr TTBR0_EL1, %0; isb"::"r"(user.shared));
    user_host_stage = 1;
    if (user_host_irq)
        user_host_irq();
    user.interrupts++;
    heard();
    user_host_stage = 0;
    resume(ctx);
    return 1;
}

#endif
