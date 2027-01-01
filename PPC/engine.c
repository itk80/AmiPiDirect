/*
    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

/*
    The way into translated code and out of it, and the loop around it.

    While translated code runs, x28 points at the state block, x0-x5 are scratch, and the guest registers named
    in ppc_gmap and ppc_fmap, CR, XER, LR and CTR sit in ARM registers. They are loaded on the way in and stored
    on the way out, so the state block is complete whenever C code looks at it.
*/

#include <stddef.h>
#include "engine.h"

#define OFF(f) ((int)offsetof(struct ppc_state, f))

/* r0-r13 and r26-r31 in x6-x25, r14-r25 in the state block. Limit: a first guess; stage 0 of the plan measures
   which registers the guest uses most and this table follows that. */
const signed char ppc_gmap[32] = {
    6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    20, 21, 22, 23, 24, 25
};

/* f0-f13, the registers a function may use without saving them and so the ones programs use most, in d8-d15 and
   d19-d24; d25 and d26 are PPC_FLAST and PPC_FKIND. These sixteen are the D registers that outlive a handler which
   interrupts translated code: a C function gives d8-d15 back as it got them, and the firmware's code is built to
   leave v19-v26 alone (INTEGRATION.md). Its graphics code does use d16-d18 and d27-d31 inside such a handler.
   ppc_run() keeps d8-d15 for its caller; the C code between two runs of translated code uses no D register. */
const signed char ppc_fmap[32] = {
    8, 9, 10, 11, 12, 13, 14, 15, 19, 20, 21, 22, 23, 24,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
};

struct ppc_stubs ppc_stubs;

/* Guest registers in or out. Neighbours in the state block go as a pair. */
static a64 *registers(a64 *p, int load)
{
    static const struct { int reg, off; } other[] = {
        { PPC_CR, OFF(cr) }, { PPC_XER, OFF(xer) }, { PPC_LR, OFF(lr) }, { PPC_CTR, OFF(ctr) }
    };

    for (int g = 0; g < 32; g++) {
        int r = ppc_gmap[g], off = OFF(gpr) + 4 * g;

        if (r < 0) continue;
        if (g < 31 && ppc_gmap[g + 1] >= 0) { pb_put(p++, load ? a_ldpw(r, ppc_gmap[g + 1], PPC_ST, off) : a_stpw(r, ppc_gmap[g + 1], PPC_ST, off)); g++; }
        else pb_put(p++, load ? a_ldr(r, PPC_ST, off) : a_str(r, PPC_ST, off));
    }
    for (int i = 0; i < 4; i += 2)
        pb_put(p++, load ? a_ldpw(other[i].reg, other[i + 1].reg, PPC_ST, other[i].off) : a_stpw(other[i].reg, other[i + 1].reg, PPC_ST, other[i].off));
    return p;
}

/* The floating-point registers, only for a guest that has MSR[FP]: without it no translated instruction touches
   them, and an interrupt handler of the guest starts without it. fp_live remembers what the way in did, because
   the platform's handler of a memory fault changes MSR before the way out runs. */
static a64 *fregisters(a64 *p, int load)
{
    for (int f = 0; f < 32; f++) {
        int r = ppc_fmap[f], off = OFF(fpr) + 8 * f;

        if (r < 0) continue;
        if (f < 31 && ppc_fmap[f + 1] >= 0) { pb_put(p++, load ? a_ldpd(r, ppc_fmap[f + 1], PPC_ST, off) : a_stpd(r, ppc_fmap[f + 1], PPC_ST, off)); f++; }
        else pb_put(p++, load ? a_ldrd(r, PPC_ST, off) : a_strd(r, PPC_ST, off));
    }
    pb_put(p++, load ? a_ldpd(PPC_FLAST, PPC_FKIND, PPC_ST, OFF(fp_last)) : a_stpd(PPC_FLAST, PPC_FKIND, PPC_ST, OFF(fp_last)));
    return p;
}
_Static_assert(offsetof(struct ppc_state, xer) == offsetof(struct ppc_state, cr) + 4 &&
               offsetof(struct ppc_state, ctr) == offsetof(struct ppc_state, lr) + 4 &&
               offsetof(struct ppc_state, ctr) <= 252 && offsetof(struct ppc_state, fpr) + 8 * 31 <= 504, "registers()");

void ppc_init(void *code, uint32_t code_bytes, intptr_t exec_delta)
{
    a64 *p, *skip;

    pb_init(code, code_bytes, exec_delta);
    p = pb_region.base;

    /* enter(x0 = state, x1 = code): the C caller's registers aside, the guest's in */
    ppc_stubs.enter = pb_exec(p);
    pb_put(p++, a_stpx_pre(29, 30, A_SP, -96));
    for (int i = 0; i < 5; i++) pb_put(p++, a_stpx(19 + 2 * i, 20 + 2 * i, A_SP, 16 + 16 * i));
    pb_put(p++, a_movx(PPC_ST, 0));
    p = registers(p, 1);
    pb_put(p++, a_ldr(2, PPC_ST, OFF(msr)));
    pb_put(p++, a_ubfx(2, 2, 13, 1));
    pb_put(p++, a_str(2, PPC_ST, OFF(fp_live)));
    skip = p++;
    p = fregisters(p, 1);
    pb_put(skip, a_cbz(2, (int)(p - skip)));
    pb_put(p++, a_br(1));

    /* exit, x0 = reason: the guest's registers back to the state block, return to the C caller */
    ppc_stubs.exit = pb_exec(p);
    p = registers(p, 0);
    pb_put(p++, a_ldr(1, PPC_ST, OFF(fp_live)));
    skip = p++;
    p = fregisters(p, 0);
    pb_put(skip, a_cbz(1, (int)(p - skip)));
    for (int i = 0; i < 5; i++) pb_put(p++, a_ldpx(19 + 2 * i, 20 + 2 * i, A_SP, 16 + 16 * i));
    pb_put(p++, a_ldpx_post(29, 30, A_SP, 96));
    pb_put(p++, a_ret());

    /* exit_link, x1 = the link of the branch that has no target yet */
    ppc_stubs.exit_link = pb_exec(p);
    pb_put(p++, a_strx(1, PPC_ST, OFF(exit_arg)));
    pb_put(p++, a_movz(0, PPC_X_LINK, 0));
    pb_put(p, a_b((int)(ppc_stubs.exit - pb_exec(p)))); p++;

    /* lookup, w0 = guest address: an indirect branch. Events are looked at here. */
    ppc_stubs.lookup = pb_exec(p);
    pb_put(p++, a_ldrx(1, PPC_ST, OFF(events)));
    pb_put(p++, a_ldrx(2, PPC_ST, OFF(event_mask)));
    pb_put(p++, a_andx(1, 1, 2));
    pb_put(p++, a_cbnzx(1, 11));
    pb_put(p++, a_ldrx(1, PPC_ST, OFF(jcache)));
    pb_put(p++, a_ldr(5, PPC_ST, OFF(mode)));
    pb_put(p++, a_ubfx(2, 0, 2, PPC_JC_BITS));
    pb_put(p++, a_addx_lsl(1, 1, 2, 4));
    pb_put(p++, a_orr(5, 5, 0));                /* the key: address and mode */
    pb_put(p++, a_ldr(3, 1, 0));
    pb_put(p++, a_cmp(3, 5));
    pb_put(p++, a_bcond(A_NE, 3));
    pb_put(p++, a_ldrx(4, 1, 8));
    pb_put(p++, a_br(4));
    ppc_stubs.miss = pb_exec(p);
    pb_put(p++, a_str(0, PPC_ST, OFF(pc)));
    pb_put(p++, a_movz(0, PPC_X_LOOKUP, 0));
    pb_put(p, a_b((int)(ppc_stubs.exit - pb_exec(p)))); p++;

    pb_region.keep = p;
    pb_begin();                                 /* again, now that empty table entries have code to point at */
    ppc_plat_flush(pb_exec(pb_region.base), pb_exec(p));
}

void ppc_flush_all(void) { pb_reset(); }
void ppc_drop_page(uint32_t address) { pb_drop_page(address); }
void ppc_drop_class(unsigned tlb_class) { pb_drop_class(tlb_class); }
void *ppc_fault_exit(void) { return ppc_stubs.exit; }

int ppc_locate(const void *exec_address, uint32_t *guest_pc)
{
    const a64 *at = exec_address;
    struct ppc_block *b = pb_at(at);
    uint32_t off, i, extra;

    if (!b) return at >= pb_exec(pb_region.base) && at < pb_exec(pb_region.keep) ? -1 : 0;     /* -1: the stubs */
    off = (uint32_t)(at - b->code);
    extra = b->loop * (b->copies ? b->copies - 1u : 0);         /* translations of an unrolled loop beyond the first */
    for (i = b->bytes / 4 + extra; i-- > 1 && b->starts[i] > off; ) ;
    if (i >= b->loop + extra) i -= extra; else if (b->loop) i %= b->loop;
    *guest_pc = (b->pc & ~3u) + 4 * i;
    return 1;
}

#if PPC_COUNTERS
int ppc_sample(const void *exec_address, uint32_t *pc, uint32_t *op)
{
    struct ppc_block *b = pb_at(exec_address);
    uint32_t at;

    if (!b || (const a64 *)exec_address >= b->code + b->body || ppc_locate(exec_address, &at) != 1) return 0;
    *pc = at;
    *op = b->ops[(at - (b->pc & ~3u)) / 4];
    return 1;
}
#endif

/*
    FPSCR. Translated code leaves the exception flags in the ARM status register, and the last result with its
    kind in two registers that the way out writes to fp_last; here they become FPSCR bits. Bit numbers below count
    from the least significant bit.

    Limit: the ARM register has one flag for every invalid operation, so VXSNAN stands for all the kinds.
    Limit: FR and FI are not kept.
*/
enum { FP_FX = 1u << 31, FP_FEX = 1 << 30, FP_VX = 1 << 29, FP_OX = 1 << 28, FP_UX = 1 << 27, FP_ZX = 1 << 26,
       FP_XX = 1 << 25, FP_VXSNAN = 1 << 24, FP_VXKINDS = 0x01f80700, FP_FPRF = 0x1f << 12, FP_FPCC = 0xf << 12 };

/* FPRF of a result. A single-precision one is a denormal below 2^-126, though the double it is held as is a
   normal number. (QEMU says normal there.) */
static uint32_t fp_class(uint64_t v, int single)
{
    uint64_t m = v & 0x7fffffffffffffffull;
    uint32_t neg = (uint32_t)(v >> 63);

    if (!m) return neg ? 0x12 : 0x02;
    if (m < (single ? 0x3810000000000000ull : 0x0010000000000000ull)) return neg ? 0x18 : 0x14;
    if (m < 0x7ff0000000000000ull) return neg ? 0x08 : 0x04;
    if (m == 0x7ff0000000000000ull) return neg ? 0x09 : 0x05;
    return m & 0x0008000000000000ull ? 0x11 : 0;
}

static uint32_t fp_summary(uint32_t f)                  /* VX and FEX follow the other bits */
{
    f &= ~(uint32_t)(FP_FEX | FP_VX | 1 << 11);
    if (f & FP_VXKINDS) f |= FP_VX;
    if ((f >> 25) & (f >> 3) & 0x1f) f |= FP_FEX;
    return f;
}

static void fp_sync(struct ppc_state *st)               /* fpscr is whole afterwards */
{
    uint64_t sr;
    uint32_t f = st->fpscr, add = 0, kind;

    __asm__ volatile("mrs %0, fpsr" : "=r"(sr));
    if (sr & 0x1f) {
        if (sr & 1) add |= FP_VXSNAN;
        if (sr & 2) add |= FP_ZX;
        if (sr & 4) add |= FP_OX;
        if (sr & 8) add |= FP_UX;
        if (sr & 16) add |= FP_XX;
        if (add & ~f) f |= FP_FX;
        f |= add;
        __asm__ volatile("msr fpsr, %0" :: "r"(0ull));
    }
    kind = (uint32_t)st->fp_last[1];
    if (!(kind & PPC_FK_SET)) f = (f & ~(uint32_t)FP_FPRF) | fp_class(st->fp_last[0], kind & PPC_FK_SINGLE) << 12;
    if (kind & PPC_FK_CC) f = (f & ~(uint32_t)FP_FPCC) | (kind & PPC_FK_CC) << 12;
    st->fp_last[1] = PPC_FK_SET;
    st->fpscr = fp_summary(f);
}

static void fp_mode(uint32_t fpscr)                     /* the rounding mode: nearest, zero, up, down */
{
    static const uint8_t arm[4] = { 0, 3, 1, 2 };

    __asm__ volatile("msr fpcr, %0" :: "r"((uint64_t)arm[fpscr & 3] << 22));
}

static void fp_cr1(struct ppc_state *st) { st->cr = (st->cr & ~0x0f000000u) | (st->fpscr >> 28) << 24; }

static void fp_op(struct ppc_state *st, uint32_t op)    /* mffs, mcrfs and the instructions that write FPSCR */
{
    uint32_t f, bit = 31 - (op >> 21 & 31), shift, mask = 0;

    fp_sync(st);
    f = st->fpscr;
    switch (op >> 1 & 0x3ff) {
    case 583:                                           /* mffs */
        st->fpr[op >> 21 & 31] = f;
        break;
    case 711:                                           /* mtfsf */
        for (int i = 0; i < 8; i++) if (op >> 17 & 1u << i) mask |= 0xfu << 4 * i;
        f = (f & ~mask) | ((uint32_t)st->fpr[op >> 11 & 31] & mask);
        break;
    case 134:                                           /* mtfsfi */
        shift = 4 * (7 - (op >> 23 & 7));
        f = (f & ~(0xfu << shift)) | (op >> 12 & 15) << shift;
        break;
    case 70:                                            /* mtfsb0 */
        if (bit != 30 && bit != 29) f &= ~(1u << bit);
        break;
    case 38:                                            /* mtfsb1; like QEMU, NI stays clear */
        if (bit != 30 && bit != 29 && bit != 2) f |= 1u << bit;
        break;
    case 64:                                            /* mcrfs: the field to CR, its exception bits cleared */
        shift = 4 * (7 - (op >> 18 & 7));
        st->cr = (st->cr & ~(0xfu << 4 * (7 - (op >> 23 & 7)))) | (f >> shift & 15) << 4 * (7 - (op >> 23 & 7));
        f &= ~((0xfu << shift) & 0x9ff80700u);
        break;
    }
    st->fpscr = fp_summary(f);
    fp_mode(st->fpscr);
    if (op & 1) fp_cr1(st);
    st->pc += 4;
}

/* The block for the key (address and mode), translated if need be. 0: the platform cannot open the code. */
static struct ppc_block *block_at(struct ppc_state *st, uint32_t key)
{
    struct ppc_block *b = pb_find(key);

    if (!b) {
        if (!ppc_plat_fetch_open(st, key & ~3u)) return 0;
        if (!pb_room()) pb_reset_full();        /* the region or an array is full: start again */
        b = ppc_translate(key);
        ppc_plat_fetch_close(st);
    }
    return b;
}

static int run(struct ppc_state *st)
{
    uint64_t (*enter)(struct ppc_state *, a64 *) = (uint64_t (*)(struct ppc_state *, a64 *))ppc_stubs.enter;
    struct ppc_block *b = 0;

    st->jcache = pb_jc;
    st->mode = (st->msr >> 5 & PPC_MODE_IR) | (st->msr >> 13 & PPC_MODE_PR);
    for (;;) {
        uint64_t why;
        uint32_t generation;
        if (st->events & st->event_mask) return PPC_EXIT_EVENT;
        if (!b && !(b = block_at(st, st->pc | st->mode))) return PPC_EXIT_EVENT;
        why = enter(st, b->code);
        generation = pb_region.generation;
        if (why == PPC_X_LINK) {
            struct ppc_link *l = (struct ppc_link *)(uintptr_t)st->exit_arg;
            uint32_t key = l->pc;

            st->pc = key & ~3u;
            if (!(b = block_at(st, key))) return PPC_EXIT_EVENT;
            if (generation == pb_region.generation) pb_link(l, b);     /* a flush took the link with it */
        } else if (why == PPC_X_LOOKUP) {
            if (!(b = block_at(st, st->pc | st->mode))) return PPC_EXIT_EVENT;
            pb_jc_set(st->pc | st->mode, b->code);
        } else if (why == PPC_X_FP) {
            fp_op(st, (uint32_t)st->exit_arg);
            b = 0;
        } else if (why == PPC_X_FPRC) {
            fp_sync(st);
            fp_cr1(st);
            b = 0;
        } else
            return (int)why;
    }
}

int ppc_run(struct ppc_state *st)
{
    uint64_t keep[8];                           /* d8-d15 are the caller's: translated code has guest registers there */
    int why;

    __asm__ volatile("stp d8, d9, [%0]\n stp d10, d11, [%0, #16]\n stp d12, d13, [%0, #32]\n stp d14, d15, [%0, #48]"
                     :: "r"(keep) : "memory");
    if (!st->fp_ready) { st->fp_ready = 1; st->fp_last[1] = PPC_FK_SET; }
    __asm__ volatile("msr fpsr, %0" :: "r"(0ull));
    fp_mode(st->fpscr);
    why = run(st);
    fp_sync(st);                                /* the platform sees FPSCR whole, and its own rounding mode */
    __asm__ volatile("msr fpcr, %0" :: "r"(0ull));
    __asm__ volatile("ldp d8, d9, [%0]\n ldp d10, d11, [%0, #16]\n ldp d12, d13, [%0, #32]\n ldp d14, d15, [%0, #48]"
                     :: "r"(keep) : "memory");
    return why;
}
