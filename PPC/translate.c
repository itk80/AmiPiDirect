/*
    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

/*
    PowerPC to AArch64, one block at a time. Written from the PowerPC architecture books and the MPC603e manual.

    A block is a run of guest instructions inside one 4 KiB page. It ends at a branch that is always taken, at
    the end of the page or after PPC_BLOCK_INSNS instructions. A conditional branch leaves the block through a
    side exit and translation goes on behind it.

    Scratch registers: w0 the effective address or the first source, w1 the second source, w2 the value of a
    store, w3 a result on its way to the state block, w4 and w5 inside one helper.
    Guest registers kept in ARM registers always have zero in the upper half of the X register.

    Where the architecture leaves a result undefined (division by zero, the reserved bits of XER) the result
    is that of QEMU, which the tests compare with.
*/

#include <stddef.h>
#include "engine.h"

#define OFF(f) ((int)offsetof(struct ppc_state, f))
#define GPR(g) (OFF(gpr) + 4 * (g))
#define E(w) do { a64 w_ = (w); pb_put(t->p++, w_); } while (0)      /* the word may be made from t->p */

#define RT(op) ((int)((op) >> 21) & 31)
#define RA(op) ((int)((op) >> 16) & 31)
#define RB(op) ((int)((op) >> 11) & 31)
#define MB(op) ((int)((op) >> 6) & 31)
#define ME(op) ((int)((op) >> 1) & 31)
#define SI(op) ((int32_t)(int16_t)(op))
#define UI(op) ((op) & 0xffffu)

struct pend { a64 *b, *check; uint32_t pc; struct ppc_link *l; int self; };

struct tr {
    a64 *p, *start;             /* where the next word goes, and the first of the block */
    uint32_t pc, mode, first;   /* the instruction in hand, the mode, and the first of the block */
    int end, npend, fp;
    int more;                   /* the branch in hand closes a copy of an unrolled loop that another follows */
    a64 *out[2 * PPC_UNROLL]; int nout;         /* the ways out of the earlier copies, to be aimed behind the last */
    int kind;                   /* what PPC_FKIND holds: -1 not known, else 0 or PPC_FK_SINGLE */
    uint32_t arith;             /* FP registers that hold a result of arithmetic made in this block: no signalling NaN */
    int last;                   /* the D register whose value is still to be copied to PPC_FLAST, or -1 */
    struct pend pend[PPC_BLOCK_INSNS + 2];
    uint16_t starts[PPC_BLOCK_INSNS];
#if PPC_COUNTERS
    uint32_t ops[PPC_BLOCK_INSNS];
#endif
};

/* Guest registers */
static int rs(struct tr *t, int g, int scratch)
{
    if (ppc_gmap[g] >= 0) return ppc_gmap[g];
    E(a_ldr(scratch, PPC_ST, GPR(g)));
    return scratch;
}
static int rd(int g) { return ppc_gmap[g] >= 0 ? ppc_gmap[g] : 3; }
static void wd(struct tr *t, int g, int reg) { if (ppc_gmap[g] < 0) E(a_str(reg, PPC_ST, GPR(g))); }

/* Constants */
static void imm(struct tr *t, int r, uint32_t v)
{
    if (!(v >> 16)) E(a_movz(r, (int)v, 0));
    else if (!(v & 0xffff)) E(a_movz(r, (int)(v >> 16), 1));
    else if ((v >> 16) == 0xffff) E(a_movn(r, (int)(~v & 0xffff), 0));
    else if ((v & 0xffff) == 0xffff) E(a_movn(r, (int)(~v >> 16), 1));
    else { E(a_movz(r, (int)(v & 0xffff), 0)); E(a_movk(r, (int)(v >> 16), 1)); }
}

static void addimm(struct tr *t, int d, int n, int32_t v)
{
    if (v == 0) { if (d != n) E(a_mov(d, n)); }
    else if (v > 0 && v < 4096) E(a_addi(d, n, v));
    else if (v < 0 && v > -4096) E(a_subi(d, n, -v));
    else { imm(t, 5, (uint32_t)v); E(a_add(d, n, 5)); }
}

enum { L_AND, L_ORR, L_EOR };
static void logi(struct tr *t, int kind, int d, int n, uint32_t v)
{
    a64 f;

    if (a_logimm(v, &f)) E(kind == L_AND ? a_andi(d, n, f) : kind == L_ORR ? a_orri(d, n, f) : a_eori(d, n, f));
    else { imm(t, 5, v); E(kind == L_AND ? a_and(d, n, 5) : kind == L_ORR ? a_orr(d, n, 5) : a_eor(d, n, 5)); }
}

static uint32_t mask(int mb, int me)
{
    uint32_t a = 0xffffffffu >> mb, b = 0xffffffffu << (31 - me);
    return mb <= me ? a & b : a | b;
}

/* Condition register and XER. CR and XER are whole in their registers: XER has SO at bit 31, OV 30, CA 29. */
static void crfield(struct tr *t, int crf, int is_unsigned)     /* from the ARM flags of a compare */
{
    E(a_movz(4, 2, 0));
    E(a_movz(5, 4, 0));
    E(a_csel(4, 5, 4, is_unsigned ? A_HI : A_GT));
    E(a_movz(5, 8, 0));
    E(a_csel(4, 5, 4, is_unsigned ? A_CC : A_LT));
    E(a_orr_lsr(4, 4, PPC_XER, 31));
    E(a_bfi(PPC_CR, 4, 28 - 4 * crf, 4));
}
static void cr0(struct tr *t, int reg) { E(a_cmpi(reg, 0)); crfield(t, 0, 0); }
static void ca_from_c(struct tr *t) { E(a_cset(4, A_CS)); E(a_bfi(PPC_XER, 4, 29, 1)); }
static void ov_from(struct tr *t, int cond)
{
    E(a_cset(4, cond)); E(a_bfi(PPC_XER, 4, 30, 1)); E(a_orr_lsl(PPC_XER, PPC_XER, 4, 31));
}
static void c_from_ca(struct tr *t) { E(a_ubfx(4, PPC_XER, 29, 1)); E(a_cmpi(4, 1)); }

/* Ways out of the block */
static void exit_with(struct tr *t, int reason, uint32_t pc)
{
    imm(t, 1, pc);
    E(a_str(1, PPC_ST, OFF(pc)));
    E(a_movz(0, reason, 0));
    E(a_b((int)(ppc_stubs.exit - pb_exec(t->p))));
}

static void link_to(struct tr *t, uint32_t target, int check)
{
    struct pend *q = &t->pend[t->npend++];

    q->pc = target | t->mode; q->check = 0; q->self = 0;
    if (check) {                        /* a branch backwards: the place where events are looked at */
        E(a_ldrx(0, PPC_ST, OFF(events)));
        E(a_ldrx(1, PPC_ST, OFF(event_mask)));
        E(a_andx(0, 0, 1));
        if (target == t->first) {       /* a loop of this block alone: straight to its start while nothing waits. The
                                           branch behind it goes to the stub for good; the link gets a word of its
                                           own there to aim (ppc_translate) */
            E(a_cbzx(0, (int)(t->start - t->p)));
            q->check = t->p; q->self = 1; E(a_b(0));
            return;
        }
        q->check = t->p; E(a_cbnzx(0, 0));
    }
    q->b = t->p; E(a_b(0));
}

/* The tests of a conditional branch. Returns the branches that skip the taken path, to be aimed by skip_here(). */
struct skips { a64 *at[2]; int n; };
static struct skips cond(struct tr *t, int bo, int bi)
{
    struct skips s = { { 0, 0 }, 0 };

    if (!(bo & 4)) {
        E(a_subi(PPC_CTR, PPC_CTR, 1));
        s.at[s.n++] = t->p; E(bo & 2 ? a_cbnz(PPC_CTR, 0) : a_cbz(PPC_CTR, 0));
    }
    if (!(bo & 16)) { s.at[s.n++] = t->p; E(bo & 8 ? a_tbz(PPC_CR, 31 - bi, 0) : a_tbnz(PPC_CR, 31 - bi, 0)); }
    return s;
}
static void skip_here(struct tr *t, struct skips s)
{
    for (int i = 0; i < s.n; i++) pb_put(s.at[i], pb_get(s.at[i]) | (a64)(t->p - s.at[i]) << 5);
}

/* Memory. The effective address is the host address. */
static int ea_d(struct tr *t, uint32_t op)
{
    int a;

    if (!RA(op)) { imm(t, 0, (uint32_t)SI(op)); return 0; }
    a = rs(t, RA(op), 0);
    if (!SI(op)) return a;
    addimm(t, 0, a, SI(op));
    return 0;
}
/* The displacement left to the access itself where its instruction can carry it: one instruction instead of two.
   The host adds in 64 bits, so the sum does not wrap at 4 GiB. Past the top, the MMU of the platform maps the page
   the guest means (PPC_MMU.cpp: faults in the second 4 GiB are those of the first). Below zero, which takes a base
   under 256, nothing can be mapped and the access is done by PPCDataAbortBody(). */
static int ea_do(struct tr *t, uint32_t op, int size, int *off)
{
    *off = 0;
    if (!RA(op) || !SI(op) || !a_memo_fits(SI(op), size)) return ea_d(t, op);
    *off = SI(op);
    return rs(t, RA(op), 0);
}
static int ea_x(struct tr *t, uint32_t op)
{
    int a, b;

    if (!RA(op)) return rs(t, RB(op), 0);
    a = rs(t, RA(op), 0); b = rs(t, RB(op), 1);
    E(a_add(0, a, b));
    return 0;
}

/* The update forms: rA becomes the address, after the access, so that one that faults leaves it alone. ea is rA's
   own register, or scratch 0 for one kept in the state block; off is what the access added to it itself. */
static void updated(struct tr *t, int g, int ea, int off)
{
    int r = ppc_gmap[g] < 0 ? ea : ppc_gmap[g];

    addimm(t, r, ea, off);
    if (ppc_gmap[g] < 0) E(a_str(r, PPC_ST, GPR(g)));
}

enum { M_W, M_B, M_H, M_HA, M_WBR, M_HBR };
static void mem(struct tr *t, int kind, int store, int g, int ea, int off, int update)
{
    if (store) {
        int s = rs(t, g, 2);

        switch (kind) {
        case M_W: E(a_memo(0xb9000000, s, ea, off, 4)); break;
        case M_B: E(a_memo(0x39000000, s, ea, off, 1)); break;
        case M_H: E(a_memo(0x79000000, s, ea, off, 2)); break;
        case M_WBR: E(a_rev(4, s)); E(a_str(4, ea, 0)); break;
        default: E(a_rev16(4, s)); E(a_strh(4, ea, 0)); break;
        }
    } else {
        int d = rd(g);

        switch (kind) {
        case M_W: E(a_memo(0xb9400000, d, ea, off, 4)); break;
        case M_B: E(a_memo(0x39400000, d, ea, off, 1)); break;
        case M_H: E(a_memo(0x79400000, d, ea, off, 2)); break;
        case M_HA: E(a_memo(0x79c00000, d, ea, off, 2)); break;
        case M_WBR: E(a_ldr(d, ea, 0)); E(a_rev(d, d)); break;
        default: E(a_ldrh(d, ea, 0)); E(a_rev16(d, d)); break;
        }
        wd(t, g, d);
    }
    if (update >= 0) updated(t, update, ea, off);
}

/* lswi and stswi: 1 to 32 bytes, four to a register from rT on, the last register filled from the top */
static void string(struct tr *t, uint32_t op, int store)
{
    int n = RB(op) ? RB(op) : 32, g = RT(op), a = RA(op) ? rs(t, RA(op), 0) : -1, off = 0, r;

    if (a < 0) E(a_movz(0, 0, 0)); else if (a) E(a_mov(0, a));     /* the address aside: a load may write rA */
    for (; n >= 4; n -= 4, off += 4, g = (g + 1) & 31) {
        if (store) E(a_str(rs(t, g, 2), 0, off));
        else { r = rd(g); E(a_ldr(r, 0, off)); wd(t, g, r); }
    }
    if (!n) return;
    if (store) {
        r = rs(t, g, 2);
        if (n >= 2) { E(a_lsri(4, r, 16)); E(a_strh(4, 0, off)); }
        if (n != 2) { E(a_lsri(4, r, n == 1 ? 24 : 8)); E(a_strb(4, 0, off + (n == 1 ? 0 : 2))); }
    } else {
        r = rd(g);
        if (n >= 2) { E(a_ldrh(4, 0, off)); E(a_lsli(r, 4, 16)); } else { E(a_ldrb(4, 0, off)); E(a_lsli(r, 4, 24)); }
        if (n == 3) { E(a_ldrb(4, 0, off + 2)); E(a_orr_lsl(r, r, 4, 8)); }
        wd(t, g, r);
    }
}

static int op31(struct tr *t, uint32_t op)
{
    int xo = (int)(op >> 1) & 0x3ff, rc = (int)op & 1, oe = xo >> 9, a, b, s, d;

    switch (xo) {
    case 0: case 32:                                    /* cmp, cmpl */
        a = rs(t, RA(op), 0); b = rs(t, RB(op), 1);
        E(a_cmp(a, b));
        crfield(t, RT(op) >> 2, xo == 32);
        return 1;

    /* Add and subtract; the forms with OE are 512 higher */
    case 266: case 266 + 512: case 10: case 10 + 512: case 138: case 138 + 512:         /* add, addc, adde */
    case 40: case 40 + 512: case 8: case 8 + 512: case 136: case 136 + 512:             /* subf, subfc, subfe */
        a = rs(t, RA(op), 0); b = rs(t, RB(op), 1); d = rd(RT(op));
        switch (xo & 511) {
        case 266: E(oe ? a_adds(d, a, b) : a_add(d, a, b)); break;
        case 10: E(a_adds(d, a, b)); ca_from_c(t); break;
        case 138: c_from_ca(t); E(a_adcs(d, a, b)); ca_from_c(t); break;
        case 40: E(oe ? a_subs(d, b, a) : a_sub(d, b, a)); break;
        case 8: E(a_subs(d, b, a)); ca_from_c(t); break;
        default: c_from_ca(t); E(a_sbcs(d, b, a)); ca_from_c(t); break;
        }
        if (oe) ov_from(t, A_VS);
        break;
    case 202: case 202 + 512: case 234: case 234 + 512:                                 /* addze, addme */
    case 200: case 200 + 512: case 232: case 232 + 512:                                 /* subfze, subfme */
        a = rs(t, RA(op), 0); d = rd(RT(op));
        E(a_movn(5, 0, 0));
        c_from_ca(t);
        switch (xo & 511) {
        case 202: E(a_adcs(d, a, A_ZR)); break;
        case 234: E(a_adcs(d, a, 5)); break;
        case 200: E(a_sbcs(d, A_ZR, a)); break;
        default: E(a_sbcs(d, 5, a)); break;
        }
        ca_from_c(t);
        if (oe) ov_from(t, A_VS);
        break;
    case 104: case 104 + 512:                           /* neg */
        a = rs(t, RA(op), 0); d = rd(RT(op));
        E(oe ? a_negs(d, a) : a_neg(d, a));
        if (oe) ov_from(t, A_VS);
        break;

    case 235: case 235 + 512:                           /* mullw */
        a = rs(t, RA(op), 0); b = rs(t, RB(op), 1); d = rd(RT(op));
        if (oe) {
            E(a_smull(4, a, b));
            E(a_cmpx_sxtw(4, 4));
            E(a_mov(d, 4));
            ov_from(t, A_NE);
        } else
            E(a_mul(d, a, b));
        break;
    case 75: case 11:                                   /* mulhw, mulhwu */
        a = rs(t, RA(op), 0); b = rs(t, RB(op), 1); d = rd(RT(op));
        E(xo == 75 ? a_smull(4, a, b) : a_umull(4, a, b));
        E(a_lsrxi(d, 4, 32));
        break;
    case 491: case 491 + 512:                           /* divw: the dividend where no quotient exists */
        a = rs(t, RA(op), 0); b = rs(t, RB(op), 1); d = rd(RT(op));
        if (oe) {
            E(a_sxtw(4, a)); E(a_sxtw(5, b));
            E(a_sdivx(4, 4, 5));
            E(a_cmpx_sxtw(4, 4));
            E(a_cset(5, A_NE));
            E(a_cmpi(b, 0));
            E(a_csinc(5, 5, A_ZR, A_NE));
            E(a_csel(d, a, 4, A_EQ));
            E(a_bfi(PPC_XER, 5, 30, 1)); E(a_orr_lsl(PPC_XER, PPC_XER, 5, 31));
        } else {
            E(a_sdiv(4, a, b));
            E(a_cmpi(b, 0));
            E(a_csel(d, a, 4, A_EQ));
        }
        break;
    case 459: case 459 + 512:                           /* divwu */
        a = rs(t, RA(op), 0); b = rs(t, RB(op), 1); d = rd(RT(op));
        E(a_udiv(4, a, b));
        E(a_cmpi(b, 0));
        E(a_csel(d, a, 4, A_EQ));
        if (oe) ov_from(t, A_EQ);
        break;

    /* Logic and shifts write rA and read rS */
    case 28: case 60: case 444: case 412: case 316: case 476: case 124: case 284:
        s = rs(t, RT(op), 0); b = rs(t, RB(op), 1); d = rd(RA(op));
        switch (xo) {
        case 28: E(a_and(d, s, b)); break;
        case 60: E(a_bic(d, s, b)); break;
        case 444: if (d != s || s != b) E(s == b ? a_mov(d, s) : a_orr(d, s, b)); break;
        case 412: E(a_orn(d, s, b)); break;
        case 316: E(a_eor(d, s, b)); break;
        case 476: E(a_and(d, s, b)); E(a_mvn(d, d)); break;
        case 124: E(a_orr(d, s, b)); E(a_mvn(d, d)); break;
        default: E(a_eon(d, s, b)); break;
        }
        goto to_ra;
    case 24:                                            /* slw: amounts 32..63 give 0 */
        s = rs(t, RT(op), 0); b = rs(t, RB(op), 1); d = rd(RA(op));
        E(a_lslvx(4, s, b)); E(a_mov(d, 4));
        goto to_ra;
    case 536:                                           /* srw */
        s = rs(t, RT(op), 0); b = rs(t, RB(op), 1); d = rd(RA(op));
        E(a_lsrvx(d, s, b));
        goto to_ra;
    case 792:                                           /* sraw: CA when a negative value loses ones */
        s = rs(t, RT(op), 0); b = rs(t, RB(op), 1); d = rd(RA(op));
        E(a_sxtw(4, s));
        E(a_asrvx(5, 4, b));
        E(a_lslvx(2, 5, b));
        E(a_cmpx(2, 4));
        E(a_cset(2, A_NE));
        E(a_and_lsr(2, 2, 4, 31));
        E(a_bfi(PPC_XER, 2, 29, 1));
        E(a_mov(d, 5));
        goto to_ra;
    case 824:                                           /* srawi */
        s = rs(t, RT(op), 0); d = rd(RA(op));
        if (RB(op)) {
            logi(t, L_AND, 4, s, (1u << RB(op)) - 1);
            E(a_cmpi(4, 0));
            E(a_cset(4, A_NE));
            E(a_and_lsr(4, 4, s, 31));
            E(a_bfi(PPC_XER, 4, 29, 1));
            E(a_asri(d, s, RB(op)));
        } else {
            E(a_bfi(PPC_XER, A_ZR, 29, 1));
            if (d != s) E(a_mov(d, s));
        }
        goto to_ra;
    case 26: s = rs(t, RT(op), 0); d = rd(RA(op)); E(a_clz(d, s)); goto to_ra;         /* cntlzw */
    case 954: s = rs(t, RT(op), 0); d = rd(RA(op)); E(a_sxtb(d, s)); goto to_ra;       /* extsb */
    case 922: s = rs(t, RT(op), 0); d = rd(RA(op)); E(a_sxth(d, s)); goto to_ra;       /* extsh */

    /* Memory: bit 5 of the number says "with update" */
    case 23: case 55: case 87: case 119: case 279: case 311: case 343: case 375:
    case 151: case 183: case 215: case 247: case 407: case 439: {
        int store = xo == 151 || xo == 183 || xo == 215 || xo == 247 || xo == 407 || xo == 439;
        int kind = xo == 23 || xo == 55 || xo == 151 || xo == 183 ? M_W
                 : xo == 87 || xo == 119 || xo == 215 || xo == 247 ? M_B : xo == 343 || xo == 375 ? M_HA : M_H;

        mem(t, kind, store, RT(op), ea_x(t, op), 0, xo & 0x20 ? RA(op) : -1);
        return 1;
    }
    case 534: mem(t, M_WBR, 0, RT(op), ea_x(t, op), 0, -1); return 1;     /* lwbrx */
    case 790: mem(t, M_HBR, 0, RT(op), ea_x(t, op), 0, -1); return 1;     /* lhbrx */
    case 662: mem(t, M_WBR, 1, RT(op), ea_x(t, op), 0, -1); return 1;     /* stwbrx */
    case 918: mem(t, M_HBR, 1, RT(op), ea_x(t, op), 0, -1); return 1;     /* sthbrx */
    case 20: {                                          /* lwarx */
        a64 *ok;

        a = ea_x(t, op); d = rd(RT(op));
        E(a_ubfx(4, a, 0, 2));                          /* not a word address: the platform's alignment exception */
        ok = t->p; E(a_cbz(4, 0));
        imm(t, 1, op); E(a_strx(1, PPC_ST, OFF(exit_arg)));
        exit_with(t, PPC_EXIT_SYSTEM, t->pc);
        pb_put(ok, pb_get(ok) | (a64)(t->p - ok) << 5);
        E(a_ldr(3, a, 0));                              /* first: a fault leaves no reservation */
        E(a_str(a, PPC_ST, OFF(reserve_addr)));
        E(a_movz(4, 1, 0)); E(a_str(4, PPC_ST, OFF(reserve)));
        if (d != 3) E(a_mov(d, 3));
        wd(t, RT(op), d);
        return 1;
    }
    /* Limit: atomic towards the guest's own programs, not towards another core that writes the same word */
    case 150:                                           /* stwcx. */
        if (!rc) return 0;
        a = ea_x(t, op); s = rs(t, RT(op), 2);
        E(a_ldr(4, PPC_ST, OFF(reserve))); E(a_ldr(5, PPC_ST, OFF(reserve_addr)));
        E(a_cmp(5, a));
        E(a_csel(4, 4, A_ZR, A_EQ));
        E(a_cbz(4, 2));
        E(a_str(s, a, 0));
        E(a_str(A_ZR, PPC_ST, OFF(reserve)));
        E(a_lsli(4, 4, 1));
        E(a_orr_lsr(4, 4, PPC_XER, 31));
        E(a_bfi(PPC_CR, 4, 28, 4));
        return 1;
    case 1014:                                          /* dcbz: 32 bytes */
        a = ea_x(t, op);
        logi(t, L_AND, 0, a, 0xffffffe0);
#if defined(PPC_A72_DCBZ_HINT)
        /* A72 streaming writes. Hint only, never replace either zero store. */
        E(0xf9800010u | ((512u / 8) << 10)); /* prfm pstl1keep, [x0,#512] */
#endif
        E(a_stpx(A_ZR, A_ZR, 0, 0)); E(a_stpx(A_ZR, A_ZR, 0, 16));
        return 1;
    /* Limit: dcbst and dcbf write nothing back. The firmware cleans the caches itself for what it gives to a device; a
       device that read guest memory without that would need them */
    case 54: case 86: case 246: case 278:               /* dcbst, dcbf, dcbtst, dcbt */
        return 1;
    /* The other cores read what the guest writes (the GL host's ring, the board's mailboxes): they have to see its writes
       in the order the guest asks for, and an ARM core reorders them freely without this. The emulated machines hardly
       ever show it. */
    case 598: E((op >> 21 & 3) == 1 ? a_dmb_ish() : a_dmb_sy()); return 1;     /* sync; lwsync */
    case 854: E(a_dmb_sy()); return 1;                  /* eieio */
    case 597: string(t, op, 0); return 1;               /* lswi */
    case 725: string(t, op, 1); return 1;               /* stswi */

    /* Registers of the machine that a program may use */
    case 19: d = rd(RT(op)); E(a_mov(d, PPC_CR)); wd(t, RT(op), d); return 1;          /* mfcr */
    case 144: {                                         /* mtcrf */
        uint32_t m = 0;

        for (int i = 0; i < 8; i++) if (op & (0x80000u >> i)) m |= 0xf0000000u >> (4 * i);
        s = rs(t, RT(op), 0);
        if (m == 0xffffffff) E(a_mov(PPC_CR, s));
        else if (m) { imm(t, 5, m); E(a_and(4, s, 5)); E(a_bic(PPC_CR, PPC_CR, 5)); E(a_orr(PPC_CR, PPC_CR, 4)); }
        return 1;
    }
    case 512:                                           /* mcrxr */
        E(a_lsri(4, PPC_XER, 28)); logi(t, L_AND, 4, 4, 0xe);          /* SO, OV, CA and a zero, as QEMU has it */
        E(a_bfi(PPC_CR, 4, 28 - 4 * (RT(op) >> 2), 4));
        logi(t, L_AND, PPC_XER, PPC_XER, 0x1fffffff);
        return 1;
    case 83:                                            /* mfmsr */
        if (t->mode & PPC_MODE_PR) return 0;
        d = rd(RT(op)); E(a_ldr(d, PPC_ST, OFF(msr))); wd(t, RT(op), d);
        return 1;
    case 339: case 467: {                               /* mfspr, mtspr: XER, LR, CTR; plain supervisor registers */
        int spr = (int)((op >> 16) & 31) | (int)((op >> 6) & 0x3e0);
        int reg = spr == 1 ? PPC_XER : spr == 8 ? PPC_LR : spr == 9 ? PPC_CTR : -1;
        int off = spr == 18 ? OFF(dsisr) : spr == 19 ? OFF(dar) : spr == 26 ? OFF(srr0) : spr == 27 ? OFF(srr1)
                : spr >= 272 && spr <= 275 ? OFF(sprg) + 4 * (spr - 272) : -1;

        if (off >= 0 && !(t->mode & PPC_MODE_PR)) {
            if (xo == 339) { d = rd(RT(op)); E(a_ldr(d, PPC_ST, off)); wd(t, RT(op), d); }
            else E(a_str(rs(t, RT(op), 0), PPC_ST, off));
            return 1;
        }
        if (reg < 0) return 0;
        if (xo == 339) { d = rd(RT(op)); E(a_mov(d, reg)); wd(t, RT(op), d); }
        else {
            s = rs(t, RT(op), 0);
            if (spr == 1) logi(t, L_AND, reg, s, 0xfff3ffff); else E(a_mov(reg, s));
        }
        return 1;
    }
    default:
        return 0;
    }
    wd(t, RT(op), d);                                   /* forms that write rD */
    if (rc) cr0(t, d);
    return 1;
to_ra:
    wd(t, RA(op), d);
    if (rc) cr0(t, d);
    return 1;
}

static int op19(struct tr *t, uint32_t op)
{
    int xo = (int)(op >> 1) & 0x3ff, bt = 31 - RT(op), ba = 31 - RA(op), bb = 31 - RB(op);
    struct skips s;

    switch (xo) {
    case 16: case 528:                                  /* bclr, bcctr */
        if (xo == 528 && !(RT(op) & 4)) return 0;
        logi(t, L_AND, 0, xo == 16 ? PPC_LR : PPC_CTR, 0xfffffffc);
        if (op & 1) imm(t, PPC_LR, t->pc + 4);
        s = cond(t, RT(op), RA(op));
        E(a_b((int)(ppc_stubs.lookup - pb_exec(t->p))));
        skip_here(t, s);
        if (!s.n) t->end = 1;
        return 1;
    case 0:                                             /* mcrf */
        E(a_ubfx(4, PPC_CR, 28 - 4 * (RA(op) >> 2), 4));
        E(a_bfi(PPC_CR, 4, 28 - 4 * (RT(op) >> 2), 4));
        return 1;
    case 257: case 449: case 193: case 225: case 33: case 289: case 129: case 417:
        E(a_lsri(4, PPC_CR, ba)); E(a_lsri(5, PPC_CR, bb));
        switch (xo) {
        case 257: E(a_and(4, 4, 5)); break;             /* crand */
        case 449: E(a_orr(4, 4, 5)); break;             /* cror */
        case 193: E(a_eor(4, 4, 5)); break;             /* crxor */
        case 225: E(a_and(4, 4, 5)); E(a_mvn(4, 4)); break;     /* crnand */
        case 33: E(a_orr(4, 4, 5)); E(a_mvn(4, 4)); break;      /* crnor */
        case 289: E(a_eon(4, 4, 5)); break;             /* creqv */
        case 129: E(a_bic(4, 4, 5)); break;             /* crandc */
        default: E(a_orn(4, 4, 5)); break;              /* crorc */
        }
        E(a_bfi(PPC_CR, 4, bt, 1));
        return 1;
    case 150: E(a_isb()); return 1;                     /* isync: with the branch before it, loads stay in order */
    }
    return 0;
}

/*
    Floating point. The registers named in ppc_fmap are in D registers all the time, the others in the state
    block; d0 to d2 hold operands that had to be loaded, d3 a result on its way to the state block, d4 and d5 are
    scratch.

    The exception bits of FPSCR are not written here: the ARM status register collects them and the engine
    moves them over when FPSCR is looked at (fp_sync() in engine.c). The same for FPRF: the last result is
    copied to PPC_FLAST, PPC_FKIND says what kind it is, and it is classified when somebody asks.

    Limit: single-precision arithmetic is the double operation rounded once more. For operands that are
    single-precision values the result is the same, except for the multiply-add forms where the sum may round
    twice. An underflow is missed when the first rounding leaves a value the second one keeps
    exactly (a tiny multiply-add result, mostly). Limit: enabled floating-point exceptions (FPSCR[VE,OE,UE,ZE,XE]) set FEX and are not delivered.
*/
#define FPR(f) (OFF(fpr) + 8 * (f))
#define FRC(op) MB(op)

static void aim(struct tr *t, a64 *at) { pb_put(at, pb_get(at) | (a64)(t->p - at) << 5); }     /* a forward cbz, tbz, b.cond */

static int fs(struct tr *t, int f, int scratch)         /* where frN is, loaded if need be */
{
    if (ppc_fmap[f] >= 0) return ppc_fmap[f];
    E(a_ldrd(scratch, PPC_ST, FPR(f)));
    return scratch;
}
static int fd(int f) { return ppc_fmap[f] >= 0 ? ppc_fmap[f] : 3; }
static void fw(struct tr *t, int f, int reg) { if (ppc_fmap[f] < 0) E(a_strd(reg, PPC_ST, FPR(f))); }

static void fp_on(struct tr *t)         /* MSR[FP]. Once in a block: MSR does not change inside one. */
{
    a64 *ok;

    if (t->fp) return;
    t->fp = 1;
    E(a_ldr(4, PPC_ST, OFF(msr)));
    ok = t->p; E(a_tbnz(4, 13, 0));
    exit_with(t, PPC_EXIT_NOFP, t->pc);
    aim(t, ok);
}

/* The result in r is a NaN and an operand was one: PowerPC returns the first NaN operand in this order,
   made quiet. ARM prefers a signalling one, and negates the addend of its negated multiply-add.
   With two operands the two rules differ only when the second is a signalling NaN (and the first a quiet one):
   fp() leaves this out when the second operand is the first one again, or a result of arithmetic. */
static void nan_order(struct tr *t, int r, int a, int b, int c)
{
    int ops[3] = { a, b, c }, n = 0;
    a64 *done[4], *next;

    E(a_fcmpd(r, r)); done[n++] = t->p; E(a_bcond(A_VC, 0));
    for (int i = 0; i < 3; i++) {
        if (ops[i] < 0) continue;
        E(a_fcmpd(ops[i], ops[i])); next = t->p; E(a_bcond(A_VC, 0));
        E(a_fmov_xd(4, ops[i])); E(a_movzx(5, 8, 3)); E(a_orrx(4, 4, 5)); E(a_fmov_dx(r, 4));
        done[n++] = t->p; E(a_bcond(A_VS, 0));
        aim(t, next);
    }
    while (n) aim(t, done[--n]);
}

/* The copy of the last result to PPC_FLAST is put off while the instructions that follow can neither leave the
   block nor fault nor change that register: the next result then takes its place. See plain(). */
static void fp_last(struct tr *t)
{
    if (t->last >= 0) E(a_fmovd(PPC_FLAST, t->last));
    t->last = -1;
}

/* frT has its value, in register r: it is what FPRF describes from now on. Inside a block the kind is known
   from one result to the next, so it is written only when it changes. A block is entered at its start only. */
static void fp_result(struct tr *t, uint32_t op, int r, int single)
{
    int kind = single ? PPC_FK_SINGLE : 0;

    fw(t, RT(op), r);
    t->arith |= 1u << RT(op);
    t->last = r;
    if (r == 3) fp_last(t);             /* d3 is nobody's register */
    if (t->kind != kind) {
        if (kind) { E(a_movz(4, kind, 0)); E(a_fmov_sw(PPC_FKIND, 4)); } else E(a_fmov_sw(PPC_FKIND, A_ZR));
        t->kind = kind;
    }
}
/* The double in src to frT, rounded to single precision if asked */
static void fp_finish(struct tr *t, uint32_t op, int src, int single)
{
    int d = fd(RT(op));

    if (single) { E(a_fcvt_sd(5, src)); E(a_fcvt_ds(d, 5)); }
    else if (d != src) E(a_fmovd(d, src));
    fp_result(t, op, d, single);
}
static void fp_rc(struct tr *t, uint32_t op)            /* a record form: CR1 from FPSCR, in C */
{
    if (op & 1) { fp_last(t); exit_with(t, PPC_X_FPRC, t->pc + 4); t->end = 1; }
}

enum { FM_LFS, FM_LFD, FM_STFS, FM_STFD, FM_STFIWX };
static void fp_mem(struct tr *t, int kind, int f, int ea, int off, int update)
{
    a64 *at, *at2;
    int r;

    /* A load that faults has not written its register yet. Guest memory is read and written through a general
       register only: the platform does an access to a device itself and takes the register from the word. */
    switch (kind) {
    case FM_LFD:
        t->arith &= ~(1u << f);
        E(a_memo(0xf9400000, 4, ea, off, 8));
        if (ppc_fmap[f] < 0) E(a_strx(4, PPC_ST, FPR(f)));
        else E(a_fmov_dx(ppc_fmap[f], 4));
        break;
    case FM_STFD:
        if (ppc_fmap[f] < 0) E(a_ldrx(4, PPC_ST, FPR(f)));
        else E(a_fmov_xd(4, ppc_fmap[f]));
        E(a_memo(0xf9000000, 4, ea, off, 8));
        break;
    case FM_STFIWX:
        E(a_fmov_xd(4, fs(t, f, 3)));
        E(a_memo(0xb9000000, 4, ea, off, 4));
        break;
    case FM_LFS:                        /* the bits widened, not converted: a signalling NaN stays one */
        r = fd(f); t->arith &= ~(1u << f);
        E(a_memo(0xb9400000, 3, ea, off, 4));
        E(a_ubfx(4, 3, 23, 8)); E(a_cmpi(4, 255));
        at = t->p; E(a_bcond(A_EQ, 0));
        E(a_fmov_sw(0, 3)); E(a_fcvt_ds(r, 0));
        at2 = t->p; E(a_b(0));
        aim(t, at);                     /* infinity or NaN */
        E(a_ubfxx(4, 3, 0, 23)); E(a_lslxi(4, 4, 29)); E(a_movzx(5, 0x7ff0, 3)); E(a_orrx(4, 4, 5));
        E(a_lsri(5, 3, 31)); E(a_orrx_lsl(4, 4, 5, 63));
        E(a_fmov_dx(r, 4));
        pb_put(at2, a_b((int)(t->p - at2)));
        fw(t, f, r);
        break;
    default:                            /* stfs: bits picked, not rounded (SINGLE() of the architecture book) */
        E(a_fmov_xd(3, fs(t, f, 3)));
        E(a_ubfxx(5, 3, 52, 11));
        E(a_lsrxi(4, 3, 62)); E(a_ubfxx(2, 3, 29, 30)); E(a_orr_lsl(4, 2, 4, 30));
        E(a_cmpi(5, 896));
        at = t->p; E(a_bcond(A_HI, 0));
        E(a_lsrxi(4, 3, 63)); E(a_lsli(4, 4, 31));      /* zero, or a single-precision denormal */
        E(a_cmpi(5, 874));
        at2 = t->p; E(a_bcond(A_CC, 0));
        E(a_ubfxx(2, 3, 0, 52)); E(a_movzx(1, 0x10, 3)); E(a_orrx(2, 2, 1));
        E(a_movz(1, 926, 0)); E(a_sub(1, 1, 5)); E(a_lsrvx(2, 2, 1));
        E(a_orr(4, 4, 2));
        aim(t, at); aim(t, at2);
        E(a_memo(0xb9000000, 4, ea, off, 4));
        break;
    }
    if (update >= 0) updated(t, update, ea, off);
}

static int fp31(struct tr *t, uint32_t op)              /* the indexed loads and stores */
{
    int kind;

    switch ((op >> 1) & 0x3ff) {
    case 535: case 567: kind = FM_LFS; break;
    case 599: case 631: kind = FM_LFD; break;
    case 663: case 695: kind = FM_STFS; break;
    case 727: case 759: kind = FM_STFD; break;
    case 983: kind = FM_STFIWX; break;
    default: return 0;
    }
    fp_on(t);
    fp_mem(t, kind, RT(op), ea_x(t, op), 0, kind != FM_STFIWX && (op & 0x40) ? RA(op) : -1);
    return 1;
}

static void fp_system(struct tr *t, uint32_t op)        /* FPSCR instructions: in C, see fp_op() */
{
    imm(t, 1, op);
    E(a_strx(1, PPC_ST, OFF(exit_arg)));
    exit_with(t, PPC_X_FP, t->pc);
    t->end = 1;
}

static int fp(struct tr *t, uint32_t op)                /* opcodes 59 and 63 */
{
    int single = (op >> 26) == 59, xo = (int)(op >> 1) & 0x3ff, a = -1, b = -1, c = -1, d, r;
    a64 *at, *at2;

    if (xo & 16) {                                      /* A forms */
        int use = 0, na, nb, nc, second, check;

        xo &= 31;
        switch (xo) {
        case 18: case 20: case 21: use = 3; break;      /* fdiv, fsub, fadd: frA, frB */
        case 25: use = 5; break;                        /* fmul: frA, frC */
        case 28: case 29: case 30: case 31: use = 7; break;     /* fmsub, fmadd, fnmsub, fnmadd */
        case 23:                                        /* fsel: frC if frA >= 0 (also -0), else frB. The bits: no exception */
            if (single) return 0;
            fp_on(t);
            a = fs(t, RA(op), 0); b = fs(t, RB(op), 1); c = fs(t, FRC(op), 2); d = fd(RT(op));
            E(a_fmov_xd(0, a));
            E(a_fmovd(3, b));
            E(a_lslxi(4, 0, 1));
            at = t->p; E(a_cbzx(4, 0));
            at2 = t->p; E(a_tbnzx(0, 63, 0));
            E(a_movzx(5, 0xffe0, 3)); E(a_cmpx(4, 5));
            E(a_bcond(A_HI, 2));                        /* a NaN */
            aim(t, at);
            E(a_fmovd(3, c));
            aim(t, at2);
            E(a_fmovd(d, 3));
            fw(t, RT(op), d);
            t->arith &= ~(1u << RT(op));
            fp_rc(t, op);
            return 1;
        case 24: case 26:                               /* fres: 1 / frB. frsqrte: 1 / sqrt(frB), in double */
            if (single != (xo == 24)) return 0;
            fp_on(t);
            b = fs(t, RB(op), 1);
            if (xo == 26) { E(a_fsqrtd(1, b)); b = 1; }
            E(a_fmovd_one(0)); E(a_fdivd(3, 0, b));
            fp_finish(t, op, 3, single); fp_rc(t, op);
            return 1;
        default:
            return 0;                                   /* fsqrt among them: the 603e does not have it */
        }
        fp_on(t);
        if (use & 1) a = fs(t, RA(op), 0);
        if (use & 2) b = fs(t, RB(op), 1);
        if (use & 4) c = fs(t, FRC(op), 2);
        /* A double result goes straight to its register. An operand in that register is copied aside first,
           for nan_order(); the copy is not on the way of the result. */
        d = fd(RT(op)); r = single ? 3 : d;
        second = use == 3 ? RB(op) : FRC(op);
        check = use == 7 || (second != RA(op) && !(t->arith >> second & 1));
        na = a; nb = b; nc = c;
        if (check) {
            if (a == r) { E(a_fmovd(0, a)); na = 0; }
            if (b == r) { E(a_fmovd(1, b)); nb = 1; }
            if (c == r) { E(a_fmovd(2, c)); nc = 2; }
        }
        switch (xo) {
        case 18: E(a_fdivd(r, a, b)); break;
        case 20: E(a_fsubd(r, a, b)); break;
        case 21: E(a_faddd(r, a, b)); break;
        case 25: E(a_fmuld(r, a, c)); break;
        case 28: case 30: E(a_fnmsubd(r, a, c, b)); break;      /* a * c - b */
        default: E(a_fmaddd(r, a, c, b)); break;                /* a * c + b */
        }
        if (check) nan_order(t, r, na, nb, nc);
        if (single) { E(a_fcvt_sd(5, 3)); E(a_fcvt_ds(d, 5)); }
        if (xo >= 30) {                                 /* negated after rounding, and a NaN is not */
            E(a_fnegd(4, d)); E(a_fcmpd(d, d)); E(a_fcseld(d, 4, d, A_VC));
        }
        fp_result(t, op, d, single); fp_rc(t, op);
        return 1;
    }

    if (single) return 0;
    switch (xo) {
    case 0: case 32:                                    /* fcmpu, fcmpo */
        if (op & 0x00600001) return 0;
        fp_on(t);
        a = fs(t, RA(op), 0); b = fs(t, RB(op), 1);
        E(xo ? a_fcmped(a, b) : a_fcmpd(a, b));
        E(a_movz(3, 8, 0)); E(a_movz(5, 4, 0)); E(a_csel(3, 3, 5, A_MI));      /* less 8, else greater 4 */
        E(a_movz(5, 2, 0)); E(a_csel(3, 5, 3, A_EQ));                          /* equal 2 */
        E(a_csinc(3, 3, A_ZR, A_VC));                                           /* unordered 1 */
        E(a_bfi(PPC_CR, 3, 28 - 4 * (RT(op) >> 2), 4));
        /* FPCC becomes this; C goes on describing the result it described */
        if (t->kind == 0) E(a_fmov_sw(PPC_FKIND, 3));
        else {
            if (t->kind < 0) { E(a_fmov_ws(4, PPC_FKIND)); logi(t, L_AND, 4, 4, PPC_FK_SINGLE | PPC_FK_SET); E(a_orr(4, 4, 3)); }
            else logi(t, L_ORR, 4, 3, (uint32_t)t->kind);
            E(a_fmov_sw(PPC_FKIND, 4));
        }
        t->kind = -1;
        /* An unordered fcmpo sets C as well: FPRF becomes the class of a quiet NaN. The architecture names FPCC
           only; QEMU does this and the 68k translator of AmigaOS 4 reads C and FU together after fcmpo. */
        if (xo) {
            E(a_tbz(3, 0, 4));
            E(a_movzx(4, 0x7ff8, 3)); E(a_fmov_dx(PPC_FLAST, 4)); E(a_fmov_sw(PPC_FKIND, 3));
        }
        return 1;
    case 12:                                            /* frsp */
        fp_on(t);
        fp_finish(t, op, fs(t, RB(op), 0), 1); fp_rc(t, op);
        return 1;
    case 14: case 15:                                   /* fctiw, fctiwz: the low word, the high one as QEMU has it */
        fp_on(t);
        b = fs(t, RB(op), 0); d = fd(RT(op));
        if (xo == 14) {                                 /* rounded as FPCR says; inexact only when in range */
            E(a_frintid(1, b)); E(a_fcvtzs_wd(3, 1));
            E(a_scvtf_dw(4, 3)); E(a_fcmpd(4, 1));
            at = t->p; E(a_bcond(A_NE, 0));
            E(a_frintxd(4, b));
            aim(t, at);
        } else
            E(a_fcvtzs_wd(3, b));
        E(a_sxtw(3, 3));
        E(a_fcmpd(b, b));
        at = t->p; E(a_bcond(A_VC, 0));
        E(a_movzx(3, 0x8000, 1));                       /* a NaN */
        aim(t, at);
        E(a_fmov_dx(d, 3));
        fw(t, RT(op), d);
        t->arith &= ~(1u << RT(op));
        fp_rc(t, op);
        return 1;
    case 40: case 72: case 136: case 264:               /* fneg, fmr, fnabs, fabs: the bits, no exception */
        fp_on(t);
        b = fs(t, RB(op), 0); d = fd(RT(op));
        if (xo == 40) E(a_fnegd(d, b));
        else if (xo == 72) { if (d != b) E(a_fmovd(d, b)); }
        else { E(a_fabsd(d, b)); if (xo == 136) E(a_fnegd(d, d)); }
        fw(t, RT(op), d);
        t->arith = (t->arith & ~(1u << RT(op))) | (t->arith >> RB(op) & 1) << RT(op);
        fp_rc(t, op);
        return 1;
    case 38: case 64: case 70: case 134: case 583: case 711:    /* mtfsb1, mcrfs, mtfsb0, mtfsfi, mffs, mtfsf */
        fp_on(t);
        fp_system(t, op);
        return 1;
    }
    return 0;
}

/* Instructions that work on registers only and always have a translation: nothing leaves the block at them,
   nothing faults, and none of them writes a floating-point register without making a result of it. */
static int plain(uint32_t op)
{
    static const uint16_t x31[] = { 0, 32, 266, 10, 138, 40, 8, 136, 202, 234, 200, 232, 104, 235, 75, 11, 491, 459,
                                    28, 60, 444, 412, 316, 476, 124, 284, 24, 536, 792, 824, 26, 954, 922 };
    static const uint8_t a63[] = { 18, 20, 21, 25, 28, 29, 30, 31 };
    uint32_t xo = op >> 1 & 0x3ff;

    switch (op >> 26) {
    case 7: case 8: case 10: case 11: case 12: case 13: case 14: case 15:
    case 20: case 21: case 23: case 24: case 25: case 26: case 27: case 28: case 29:
        return 1;
    case 31:
        for (unsigned i = 0; i < sizeof x31 / sizeof x31[0]; i++) if (xo == x31[i]) return 1;
        return 0;
    case 59: case 63:                                   /* arithmetic that is not a record form */
        if (op & 1) return 0;
        for (unsigned i = 0; i < sizeof a63; i++) if ((xo & 31) == a63[i]) return 1;
        return 0;
    }
    return 0;
}

/* One instruction. 0: no translation. */
static int one(struct tr *t, uint32_t op)
{
    int a, s, d, sh;
    uint32_t m, target;
    struct skips sk;
    static const signed char memkind[] = { M_W, M_B, M_W, M_B, M_H, M_HA, M_H };

    switch (op >> 26) {
    case 7:                                             /* mulli */
        a = rs(t, RA(op), 0); d = rd(RT(op));
        imm(t, 5, (uint32_t)SI(op)); E(a_mul(d, a, 5));
        wd(t, RT(op), d);
        return 1;
    case 8:                                             /* subfic */
        a = rs(t, RA(op), 0); d = rd(RT(op));
        imm(t, 5, (uint32_t)SI(op)); E(a_subs(d, 5, a));
        ca_from_c(t);
        wd(t, RT(op), d);
        return 1;
    case 10:                                            /* cmpli */
        a = rs(t, RA(op), 0);
        if (UI(op) < 4096) E(a_cmpi(a, (int)UI(op))); else { imm(t, 5, UI(op)); E(a_cmp(a, 5)); }
        crfield(t, RT(op) >> 2, 1);
        return 1;
    case 11:                                            /* cmpi */
        a = rs(t, RA(op), 0);
        if (SI(op) >= 0 && SI(op) < 4096) E(a_cmpi(a, SI(op)));
        else if (SI(op) < 0 && SI(op) > -4096) E(a_cmni(a, -SI(op)));
        else { imm(t, 5, (uint32_t)SI(op)); E(a_cmp(a, 5)); }
        crfield(t, RT(op) >> 2, 0);
        return 1;
    case 12: case 13:                                   /* addic, addic. */
        a = rs(t, RA(op), 0); d = rd(RT(op));
        if (SI(op) >= 0 && SI(op) < 4096) E(a_addsi(d, a, SI(op)));
        else if (SI(op) < 0 && SI(op) > -4096) E(a_subsi(d, a, -SI(op)));
        else { imm(t, 5, (uint32_t)SI(op)); E(a_adds(d, a, 5)); }
        ca_from_c(t);
        wd(t, RT(op), d);
        if ((op >> 26) == 13) cr0(t, d);
        return 1;
    case 14: case 15:                                   /* addi, addis */
        d = rd(RT(op));
        m = (op >> 26) == 14 ? (uint32_t)SI(op) : UI(op) << 16;
        if (RA(op)) addimm(t, d, rs(t, RA(op), 0), (int32_t)m); else imm(t, d, m);
        wd(t, RT(op), d);
        return 1;
    case 16:                                            /* bc */
        target = (op & 2 ? 0 : t->pc) + (uint32_t)(SI(op) & ~3);
        if (op & 1) imm(t, PPC_LR, t->pc + 4);
        sk = cond(t, RT(op), RA(op));
        if (t->more) {                                  /* an unrolled loop: taken, on into the next copy */
            for (int i = 0; i < sk.n; i++) t->out[t->nout++] = sk.at[i];
#if PPC_UNROLL > 1
            /* A taken back edge is an event boundary even between copies.
               Never give this exit to pb_link: it could target this very block. */
            E(a_ldrx(0, PPC_ST, OFF(events)));
            E(a_ldrx(1, PPC_ST, OFF(event_mask)));
            E(a_andx(0, 0, 1));
            a64 *skip = t->p;
            E(a_b(0));
            exit_with(t, PPC_EXIT_EVENT, target);
            pb_put(skip, a_cbzx(0, (int)(t->p - skip)));
#endif
            return 1;
        }
        link_to(t, target, target <= t->pc);
        skip_here(t, sk);
        if (!sk.n) t->end = 1;
        return 1;
    case 17:                                            /* sc */
        if (!(op & 2)) return 0;
        exit_with(t, PPC_EXIT_SC, t->pc + 4);
        t->end = 1;
        return 1;
    case 18:                                            /* b */
        target = (op & 2 ? 0 : t->pc) + (uint32_t)((int32_t)(op << 6) >> 6 & ~3);
        if (op & 1) imm(t, PPC_LR, t->pc + 4);
        link_to(t, target, target <= t->pc);
        t->end = 1;
        return 1;
    case 19:
        return op19(t, op);
    case 20:                                            /* rlwimi */
        s = rs(t, RT(op), 0); a = rs(t, RA(op), 1); d = rd(RA(op));
        sh = RB(op); m = mask(MB(op), ME(op));
        if (sh) { E(a_rori(4, s, 32 - sh)); s = 4; }
        if (m == 0xffffffff) { if (d != s) E(a_mov(d, s)); }
        else { logi(t, L_AND, 4, s, m); logi(t, L_AND, 2, a, ~m); E(a_orr(d, 4, 2)); }
        goto to_ra;
    case 21:                                            /* rlwinm */
        s = rs(t, RT(op), 0); d = rd(RA(op));
        sh = RB(op); m = mask(MB(op), ME(op));
        if (m == 0xffffffff) { if (sh) E(a_rori(d, s, 32 - sh)); else if (d != s) E(a_mov(d, s)); }
        else { if (sh) { E(a_rori(4, s, 32 - sh)); s = 4; } logi(t, L_AND, d, s, m); }
        goto to_ra;
    case 23:                                            /* rlwnm */
        s = rs(t, RT(op), 0); a = rs(t, RB(op), 1); d = rd(RA(op));
        m = mask(MB(op), ME(op));
        E(a_neg(4, a)); E(a_rorv(4, s, 4));
        if (m == 0xffffffff) E(a_mov(d, 4)); else logi(t, L_AND, d, 4, m);
        goto to_ra;
    case 24: case 25: case 26: case 27:                 /* ori, oris, xori, xoris */
        s = rs(t, RT(op), 0); d = rd(RA(op));
        m = op & 0x04000000 ? UI(op) << 16 : UI(op);
        if (!m) { if (d != s) E(a_mov(d, s)); }
        else logi(t, (op >> 26) < 26 ? L_ORR : L_EOR, d, s, m);
        wd(t, RA(op), d);
        return 1;
    case 28: case 29:                                   /* andi., andis. */
        s = rs(t, RT(op), 0); d = rd(RA(op));
        logi(t, L_AND, d, s, op & 0x04000000 ? UI(op) << 16 : UI(op));
        wd(t, RA(op), d);
        cr0(t, d);
        return 1;
    case 31:
        return op31(t, op) || fp31(t, op);
    case 32: case 33: case 34: case 35: case 36: case 37: case 38: case 39:
    case 40: case 41: case 42: case 43: case 44: case 45: {
        int n = (int)(op >> 26) - 32, store = n == 4 || n == 5 || n == 6 || n == 7 || n == 12 || n == 13;

        static const signed char bytes[] = { 4, 1, 4, 1, 2, 2, 2 };
        int off = 0, ea;

        /* a load with update into its own base is an invalid form: as before, the address wins */
        ea = (n & 1) && !store && RT(op) == RA(op) ? ea_d(t, op) : ea_do(t, op, bytes[n >> 1], &off);

        mem(t, memkind[n >> 1], store, RT(op), ea, off, n & 1 ? RA(op) : -1);
        return 1;
    }
    case 48: case 49: case 50: case 51: case 52: case 53: case 54: case 55: {       /* lfs to stfdu */
        static const signed char kind[] = { FM_LFS, FM_LFD, FM_STFS, FM_STFD };
        int n = (int)(op >> 26) - 48, off = 0, ea;

        fp_on(t);
        ea = ea_do(t, op, n & 2 ? 8 : 4, &off);
        fp_mem(t, kind[n >> 1], RT(op), ea, off, n & 1 ? RA(op) : -1);
        return 1;
    }
    case 59: case 63:
        return fp(t, op);
    case 46: case 47:                                   /* lmw, stmw */
        a = ea_d(t, op);
        if (a) { E(a_mov(0, a)); a = 0; }
        for (int g = RT(op); g < 32; g++) {
            /* Limit: a run that crosses the top of the address space is not wrapped to address 0 */
            if ((op >> 26) == 46) { d = rd(g); E(a_ldr(d, a, 4 * (g - RT(op)))); wd(t, g, d); }
            else E(a_str(rs(t, g, 2), a, 4 * (g - RT(op))));
        }
        return 1;
    }
    return 0;
to_ra:
    wd(t, RA(op), d);
    if (op & 1) cr0(t, d);
    return 1;
}


/* A conditional branch back to the first instruction of the block, which is then a loop of this block alone */
static int closes(const struct tr *t, uint32_t op)
{
    return (op >> 26) == 16 && !(op & 3) && (~op & 0x02800000)          /* bc, relative, not linking, with a test */
        && t->pc + (uint32_t)(SI(op) & ~3) == t->first;
}

struct ppc_block *ppc_translate(uint32_t key)
{
    static struct tr tr;
    struct tr *t = &tr;
    struct ppc_block *b;
    a64 *start = pb_region.p;
    uint32_t op, pc = key & ~3u, n = 0, m = 0, loop = 0;        /* m translations of n instructions */

    t->p = t->start = start; t->pc = t->first = pc; t->mode = key & 3; t->end = t->npend = t->fp = 0; t->kind = -1; t->arith = 0; t->last = -1;
    t->more = t->nout = 0;
    do {
        t->starts[m++] = (uint16_t)(t->p - start); n++;
        op = ppc_plat_fetch(t->pc);
#if PPC_COUNTERS
        t->ops[n - 1] = op;
#endif
        if (!plain(op)) fp_last(t);
        /* A short loop is translated PPC_UNROLL times in a row: each taken back edge checks events, and a turn
           ends in a branch not taken. Each copy is the translation of the same instructions at the same addresses, so
           what the translator knows of the floating-point state carries on from one into the next. */
        if (PPC_UNROLL > 1 && !loop && n <= PPC_UNROLL_INSNS && m + (PPC_UNROLL - 1) * n <= PPC_BLOCK_INSNS && closes(t, op)) {
            loop = n;
            for (int c = PPC_UNROLL - 1; c; c--) {
                t->more = 1; one(t, op); t->more = 0;   /* the closing branch only: others in the loop are as ever */
                for (uint32_t i = 0; i < n; i++) {
                    t->pc = pc + 4 * i;
                    t->starts[m++] = (uint16_t)(t->p - start);
                    op = ppc_plat_fetch(t->pc);
                    if (!plain(op)) fp_last(t);
                    if (i < n - 1) one(t, op);
                }
            }
        }
        if (!one(t, op)) {                              /* out, with the word: the platform does it */
            fp_last(t);
            imm(t, 1, op);
            E(a_strx(1, PPC_ST, OFF(exit_arg)));
            exit_with(t, PPC_EXIT_SYSTEM, t->pc);
            t->end = 1;
        }
        /* the last closing branch of an unrolled loop is done: here is where the earlier copies leave the loop. What
           is known of the floating-point registers is what the last copy left, and they did fewer turns */
        if (t->nout) { t->kind = -1; t->arith = 0; }
        for (; t->nout; t->nout--) pb_put(t->out[t->nout - 1], pb_get(t->out[t->nout - 1]) | (a64)(t->p - t->out[t->nout - 1]) << 5);
        t->pc += 4;
#if PPC_UNROLL > 1 && defined(PPC_SPLIT_TAIL) && PPC_SPLIT_TAIL
        /* Keep the continuation independent of which copy exited. The
           normal fall-through link below can still chain to the next block. */
        if (loop) break;
#endif
    } while (!t->end && m < PPC_BLOCK_INSNS && (t->pc & 0xfff));
    if (!t->end) { fp_last(t); link_to(t, t->pc, 0); }

    b = pb_add(key, t->pc - pc, pb_exec(start));
#if PPC_COUNTERS
    b->body = (uint32_t)(t->p - start);
#endif
    for (int i = 0; i < t->npend; i++) {                /* each way out: a stub that asks for its target */
        struct pend *q = &t->pend[i];
        struct ppc_link *l = q->l = pb_link_new(q->self ? t->p + 4 : q->b, t->p, q->pc);

        if (q->self) pb_put(q->check, a_b((int)(t->p - q->check)));
        else {
            pb_put(q->b, a_b((int)(t->p - q->b)));
            if (q->check) pb_put(q->check, a_cbnzx(0, (int)(t->p - q->check)));
        }
        E(a_ldrx_lit(1, 2));
        E(a_b((int)(ppc_stubs.exit_link - pb_exec(t->p))));
        memcpy(t->p, &l, sizeof l);
        t->p += 2;
        if (q->self) E(a_b(-4));                        /* never run: the word the link aims */
    }
    b->words = (uint32_t)(t->p - start);
    b->starts = (uint16_t *)t->p;                       /* kept behind the code, for ppc_locate() */
    memcpy(t->p, t->starts, 2 * m);
    t->p += (m + 1) / 2;
    if (loop) { b->loop = (uint8_t)loop; b->copies = PPC_UNROLL; }
#if PPC_COUNTERS
    b->ops = (uint32_t *)t->p;
    memcpy(t->p, t->ops, 4 * n);
    t->p += n;
#endif
    pb_region.p = t->p;
    ppc_plat_flush(pb_exec(start), pb_exec(start + b->words));
    for (int i = 0; i < t->npend; i++) {                /* targets that exist, the block itself among them */
        struct ppc_block *to = pb_find(t->pend[i].pc);

        if (to) pb_link(t->pend[i].l, to);
    }
    return b;
}
