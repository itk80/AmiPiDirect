/*
    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

/*
    AArch64 instruction words for the PowerPC engine. Each function returns one word.
    Written from the A64 instruction descriptions of the Arm Architecture Reference Manual.
    Every form is compared with the assembler of binutils by harness/jit/unit.sh.

    Names: no suffix works on W registers (32 bits), a trailing x on X registers (64 bits).
    Branch offsets count instructions, not bytes.
*/

#ifndef PPC_A64_H
#define PPC_A64_H

#include <stdint.h>

typedef uint32_t a64;

enum { A_EQ, A_NE, A_CS, A_CC, A_MI, A_PL, A_VS, A_VC, A_HI, A_LS, A_GE, A_LT, A_GT, A_LE };
enum { A_LSL, A_LSR, A_ASR, A_ROR };
enum { A_ZR = 31, A_SP = 31 };

static inline a64 a_rrr(a64 op, int d, int n, int m) { return op | (a64)m << 16 | (a64)n << 5 | (a64)d; }
static inline a64 a_sh(a64 op, int d, int n, int m, int type, int amount)
{
    return a_rrr(op, d, n, m) | (a64)type << 22 | (a64)amount << 10;
}

/* Add, subtract */
static inline a64 a_add(int d, int n, int m) { return a_rrr(0x0b000000, d, n, m); }
static inline a64 a_adds(int d, int n, int m) { return a_rrr(0x2b000000, d, n, m); }
static inline a64 a_sub(int d, int n, int m) { return a_rrr(0x4b000000, d, n, m); }
static inline a64 a_subs(int d, int n, int m) { return a_rrr(0x6b000000, d, n, m); }
static inline a64 a_addx(int d, int n, int m) { return a_rrr(0x8b000000, d, n, m); }
static inline a64 a_addx_lsl(int d, int n, int m, int amount) { return a_sh(0x8b000000, d, n, m, A_LSL, amount); }
static inline a64 a_subsx(int d, int n, int m) { return a_rrr(0xeb000000, d, n, m); }
static inline a64 a_cmp(int n, int m) { return a_subs(A_ZR, n, m); }
static inline a64 a_cmpx(int n, int m) { return a_subsx(A_ZR, n, m); }
static inline a64 a_neg(int d, int m) { return a_sub(d, A_ZR, m); }
static inline a64 a_negs(int d, int m) { return a_subs(d, A_ZR, m); }
static inline a64 a_adc(int d, int n, int m) { return a_rrr(0x1a000000, d, n, m); }
static inline a64 a_adcs(int d, int n, int m) { return a_rrr(0x3a000000, d, n, m); }
static inline a64 a_sbc(int d, int n, int m) { return a_rrr(0x5a000000, d, n, m); }
static inline a64 a_sbcs(int d, int n, int m) { return a_rrr(0x7a000000, d, n, m); }

/* Immediate 0..4095 */
static inline a64 a_ri(a64 op, int d, int n, int imm) { return op | (a64)imm << 10 | (a64)n << 5 | (a64)d; }
static inline a64 a_addi(int d, int n, int imm) { return a_ri(0x11000000, d, n, imm); }
static inline a64 a_addsi(int d, int n, int imm) { return a_ri(0x31000000, d, n, imm); }
static inline a64 a_subi(int d, int n, int imm) { return a_ri(0x51000000, d, n, imm); }
static inline a64 a_subsi(int d, int n, int imm) { return a_ri(0x71000000, d, n, imm); }
static inline a64 a_addxi(int d, int n, int imm) { return a_ri(0x91000000, d, n, imm); }
static inline a64 a_subxi(int d, int n, int imm) { return a_ri(0xd1000000, d, n, imm); }
static inline a64 a_cmpi(int n, int imm) { return a_subsi(A_ZR, n, imm); }
static inline a64 a_cmni(int n, int imm) { return a_addsi(A_ZR, n, imm); }
static inline a64 a_cmpx_sxtw(int n, int m) { return 0xeb20c01f | (a64)m << 16 | (a64)n << 5; }

/* Logic */
static inline a64 a_and(int d, int n, int m) { return a_rrr(0x0a000000, d, n, m); }
static inline a64 a_bic(int d, int n, int m) { return a_rrr(0x0a200000, d, n, m); }
static inline a64 a_orr(int d, int n, int m) { return a_rrr(0x2a000000, d, n, m); }
static inline a64 a_orn(int d, int n, int m) { return a_rrr(0x2a200000, d, n, m); }
static inline a64 a_eor(int d, int n, int m) { return a_rrr(0x4a000000, d, n, m); }
static inline a64 a_eon(int d, int n, int m) { return a_rrr(0x4a200000, d, n, m); }
static inline a64 a_ands(int d, int n, int m) { return a_rrr(0x6a000000, d, n, m); }
static inline a64 a_and_lsr(int d, int n, int m, int amount) { return a_sh(0x0a000000, d, n, m, A_LSR, amount); }
static inline a64 a_orr_lsl(int d, int n, int m, int amount) { return a_sh(0x2a000000, d, n, m, A_LSL, amount); }
static inline a64 a_orr_lsr(int d, int n, int m, int amount) { return a_sh(0x2a000000, d, n, m, A_LSR, amount); }
static inline a64 a_mov(int d, int m) { return a_orr(d, A_ZR, m); }
static inline a64 a_mvn(int d, int m) { return a_orn(d, A_ZR, m); }
static inline a64 a_tst(int n, int m) { return a_ands(A_ZR, n, m); }
static inline a64 a_movx(int d, int m) { return a_rrr(0xaa000000, d, A_ZR, m); }

/* Logical immediate. a_logimm() gives the field for a value that has one: a run of ones, rotated, repeated in
   elements of 2, 4, 8, 16 or 32 bits. Returns 0 for a value that cannot be written (among them 0 and all ones). */
static inline int a_logimm(uint32_t v, a64 *field)
{
    unsigned e = 32, ones, r;
    uint32_t m, elt, x;

    if (v == 0 || v == 0xffffffffu) return 0;
    while (e > 2 && (v & ((1u << e / 2) - 1)) == ((v >> e / 2) & ((1u << e / 2) - 1))) e /= 2;
    m = e == 32 ? 0xffffffffu : (1u << e) - 1;
    elt = v & m;
    for (r = e; r < 32; r += e) if (((v >> r) & m) != elt) return 0;
    ones = (unsigned)__builtin_popcount(elt);
    for (r = 0; r < e; r++) {
        x = r ? ((elt >> r) | (elt << (e - r))) & m : elt;
        if (x == (ones == 32 ? 0xffffffffu : (1u << ones) - 1)) {
            *field = (a64)((e - r) % e) << 16 | (a64)((~(e * 2 - 1) & 0x3f) | (ones - 1)) << 10;
            return 1;
        }
    }
    return 0;
}
static inline a64 a_andi(int d, int n, a64 field) { return 0x12000000 | field | (a64)n << 5 | (a64)d; }
static inline a64 a_orri(int d, int n, a64 field) { return 0x32000000 | field | (a64)n << 5 | (a64)d; }
static inline a64 a_eori(int d, int n, a64 field) { return 0x52000000 | field | (a64)n << 5 | (a64)d; }
static inline a64 a_andsi(int d, int n, a64 field) { return 0x72000000 | field | (a64)n << 5 | (a64)d; }

/* Move wide: imm16 at 16 * hw */
static inline a64 a_movz(int d, int imm16, int hw) { return 0x52800000 | (a64)hw << 21 | (a64)imm16 << 5 | (a64)d; }
static inline a64 a_movn(int d, int imm16, int hw) { return 0x12800000 | (a64)hw << 21 | (a64)imm16 << 5 | (a64)d; }
static inline a64 a_movk(int d, int imm16, int hw) { return 0x72800000 | (a64)hw << 21 | (a64)imm16 << 5 | (a64)d; }
static inline a64 a_movzx(int d, int imm16, int hw) { return 0xd2800000 | (a64)hw << 21 | (a64)imm16 << 5 | (a64)d; }
static inline a64 a_movkx(int d, int imm16, int hw) { return 0xf2800000 | (a64)hw << 21 | (a64)imm16 << 5 | (a64)d; }

/* Shifts by a register: W forms take the amount modulo 32, X forms modulo 64 */
static inline a64 a_lslv(int d, int n, int m) { return a_rrr(0x1ac02000, d, n, m); }
static inline a64 a_lsrv(int d, int n, int m) { return a_rrr(0x1ac02400, d, n, m); }
static inline a64 a_asrv(int d, int n, int m) { return a_rrr(0x1ac02800, d, n, m); }
static inline a64 a_rorv(int d, int n, int m) { return a_rrr(0x1ac02c00, d, n, m); }
static inline a64 a_lslvx(int d, int n, int m) { return a_rrr(0x9ac02000, d, n, m); }
static inline a64 a_lsrvx(int d, int n, int m) { return a_rrr(0x9ac02400, d, n, m); }
static inline a64 a_asrvx(int d, int n, int m) { return a_rrr(0x9ac02800, d, n, m); }

/* Bit fields */
static inline a64 a_bf(a64 op, int d, int n, int immr, int imms)
{
    return op | (a64)immr << 16 | (a64)imms << 10 | (a64)n << 5 | (a64)d;
}
static inline a64 a_ubfm(int d, int n, int immr, int imms) { return a_bf(0x53000000, d, n, immr, imms); }
static inline a64 a_sbfm(int d, int n, int immr, int imms) { return a_bf(0x13000000, d, n, immr, imms); }
static inline a64 a_bfm(int d, int n, int immr, int imms) { return a_bf(0x33000000, d, n, immr, imms); }
static inline a64 a_ubfmx(int d, int n, int immr, int imms) { return a_bf(0xd3400000, d, n, immr, imms); }
static inline a64 a_sbfmx(int d, int n, int immr, int imms) { return a_bf(0x93400000, d, n, immr, imms); }
static inline a64 a_lsli(int d, int n, int s) { return a_ubfm(d, n, (32 - s) & 31, 31 - s); }
static inline a64 a_lsri(int d, int n, int s) { return a_ubfm(d, n, s, 31); }
static inline a64 a_asri(int d, int n, int s) { return a_sbfm(d, n, s, 31); }
static inline a64 a_lsrxi(int d, int n, int s) { return a_ubfmx(d, n, s, 63); }
static inline a64 a_asrxi(int d, int n, int s) { return a_sbfmx(d, n, s, 63); }
static inline a64 a_ubfx(int d, int n, int lsb, int width) { return a_ubfm(d, n, lsb, lsb + width - 1); }
static inline a64 a_ubfiz(int d, int n, int lsb, int width) { return a_ubfm(d, n, (32 - lsb) & 31, width - 1); }
static inline a64 a_bfi(int d, int n, int lsb, int width) { return a_bfm(d, n, (32 - lsb) & 31, width - 1); }
static inline a64 a_sxtb(int d, int n) { return a_sbfm(d, n, 0, 7); }
static inline a64 a_sxth(int d, int n) { return a_sbfm(d, n, 0, 15); }
static inline a64 a_sxtw(int d, int n) { return a_sbfmx(d, n, 0, 31); }
static inline a64 a_uxth(int d, int n) { return a_ubfm(d, n, 0, 15); }
static inline a64 a_rori(int d, int n, int s) { return 0x13800000 | (a64)n << 16 | (a64)s << 10 | (a64)n << 5 | (a64)d; }

/* Multiply, divide, counts, byte order */
static inline a64 a_mul(int d, int n, int m) { return a_rrr(0x1b007c00, d, n, m); }
static inline a64 a_smull(int d, int n, int m) { return a_rrr(0x9b207c00, d, n, m); }
static inline a64 a_umull(int d, int n, int m) { return a_rrr(0x9ba07c00, d, n, m); }
static inline a64 a_sdiv(int d, int n, int m) { return a_rrr(0x1ac00c00, d, n, m); }
static inline a64 a_sdivx(int d, int n, int m) { return a_rrr(0x9ac00c00, d, n, m); }
static inline a64 a_udiv(int d, int n, int m) { return a_rrr(0x1ac00800, d, n, m); }
static inline a64 a_clz(int d, int n) { return 0x5ac01000 | (a64)n << 5 | (a64)d; }
static inline a64 a_rev(int d, int n) { return 0x5ac00800 | (a64)n << 5 | (a64)d; }
static inline a64 a_rev16(int d, int n) { return 0x5ac00400 | (a64)n << 5 | (a64)d; }

/* Conditional select */
static inline a64 a_csel(int d, int n, int m, int c) { return a_rrr(0x1a800000, d, n, m) | (a64)c << 12; }
static inline a64 a_csinc(int d, int n, int m, int c) { return a_rrr(0x1a800400, d, n, m) | (a64)c << 12; }
static inline a64 a_cset(int d, int c) { return a_csinc(d, A_ZR, A_ZR, c ^ 1); }

/* Memory, base register plus an unsigned offset that is a multiple of the size (up to 4095 times the size) */
static inline a64 a_mem(a64 op, int t, int n, int scaled) { return op | (a64)scaled << 10 | (a64)n << 5 | (a64)t; }
/* The same with any offset the instruction can carry: where it is not such a multiple, the form with -256 to 255
   (ldur, stur). The caller keeps to those ranges. */
static inline a64 a_memo(a64 op, int t, int n, int off, int size)
{
    return off >= 0 && !(off % size) ? a_mem(op, t, n, off / size)
                                     : (op & ~(a64)0x01000000) | ((a64)off & 0x1ff) << 12 | (a64)n << 5 | (a64)t;
}
static inline int a_memo_fits(int off, int size) { return (off >= 0 && !(off % size) && off / size <= 4095) || (off >= -256 && off <= 255); }
static inline a64 a_ldr(int t, int n, int off) { return a_mem(0xb9400000, t, n, off / 4); }
static inline a64 a_str(int t, int n, int off) { return a_mem(0xb9000000, t, n, off / 4); }
static inline a64 a_ldrx(int t, int n, int off) { return a_mem(0xf9400000, t, n, off / 8); }
static inline a64 a_strx(int t, int n, int off) { return a_mem(0xf9000000, t, n, off / 8); }
static inline a64 a_ldrh(int t, int n, int off) { return a_mem(0x79400000, t, n, off / 2); }
static inline a64 a_ldrsh(int t, int n, int off) { return a_mem(0x79c00000, t, n, off / 2); }
static inline a64 a_strh(int t, int n, int off) { return a_mem(0x79000000, t, n, off / 2); }
static inline a64 a_ldrb(int t, int n, int off) { return a_mem(0x39400000, t, n, off); }
static inline a64 a_strb(int t, int n, int off) { return a_mem(0x39000000, t, n, off); }

/* Pairs of X registers, offset a multiple of 8 in -512..504 */
static inline a64 a_pair(a64 op, int t, int t2, int n, int off)
{
    return op | (a64)((off / 8) & 0x7f) << 15 | (a64)t2 << 10 | (a64)n << 5 | (a64)t;
}
static inline a64 a_stpx(int t, int t2, int n, int off) { return a_pair(0xa9000000, t, t2, n, off); }
static inline a64 a_ldpx(int t, int t2, int n, int off) { return a_pair(0xa9400000, t, t2, n, off); }
static inline a64 a_stpx_pre(int t, int t2, int n, int off) { return a_pair(0xa9800000, t, t2, n, off); }
static inline a64 a_ldpx_post(int t, int t2, int n, int off) { return a_pair(0xa8c00000, t, t2, n, off); }
/* Pairs of W registers, offset a multiple of 4 in -256..252 */
static inline a64 a_pairw(a64 op, int t, int t2, int n, int off)
{
    return op | (a64)((off / 4) & 0x7f) << 15 | (a64)t2 << 10 | (a64)n << 5 | (a64)t;
}
static inline a64 a_stpw(int t, int t2, int n, int off) { return a_pairw(0x29000000, t, t2, n, off); }
static inline a64 a_ldpw(int t, int t2, int n, int off) { return a_pairw(0x29400000, t, t2, n, off); }

/* Branches */
static inline a64 a_b(int off) { return 0x14000000 | ((a64)off & 0x03ffffff); }
static inline a64 a_bcond(int c, int off) { return 0x54000000 | ((a64)off & 0x7ffff) << 5 | (a64)c; }
static inline a64 a_cbz(int t, int off) { return 0x34000000 | ((a64)off & 0x7ffff) << 5 | (a64)t; }
static inline a64 a_cbnz(int t, int off) { return 0x35000000 | ((a64)off & 0x7ffff) << 5 | (a64)t; }
static inline a64 a_cbnzx(int t, int off) { return 0xb5000000 | ((a64)off & 0x7ffff) << 5 | (a64)t; }
static inline a64 a_tbz(int t, int bit, int off) { return 0x36000000 | (a64)bit << 19 | ((a64)off & 0x3fff) << 5 | (a64)t; }
static inline a64 a_tbnz(int t, int bit, int off) { return 0x37000000 | (a64)bit << 19 | ((a64)off & 0x3fff) << 5 | (a64)t; }
static inline a64 a_br(int n) { return 0xd61f0000 | (a64)n << 5; }
static inline a64 a_dmb_sy(void) { return 0xd5033fbf; }
static inline a64 a_dmb_ish(void) { return 0xd5033bbf; }
static inline a64 a_isb(void) { return 0xd5033fdf; }
static inline a64 a_ret(void) { return 0xd65f03c0; }
static inline a64 a_ldrx_lit(int t, int off) { return 0x58000000 | ((a64)off & 0x7ffff) << 5 | (a64)t; }
static inline a64 a_brk(int imm16) { return 0xd4200000 | (a64)imm16 << 5; }

/* Floating point, scalar. A trailing d works on doubles, s on singles. */
static inline a64 a_fmovd(int d, int n) { return 0x1e604000 | (a64)n << 5 | (a64)d; }
static inline a64 a_fabsd(int d, int n) { return 0x1e60c000 | (a64)n << 5 | (a64)d; }
static inline a64 a_fnegd(int d, int n) { return 0x1e614000 | (a64)n << 5 | (a64)d; }
static inline a64 a_fsqrtd(int d, int n) { return 0x1e61c000 | (a64)n << 5 | (a64)d; }
static inline a64 a_frintxd(int d, int n) { return 0x1e674000 | (a64)n << 5 | (a64)d; }     /* the same, and says when inexact */
static inline a64 a_fmovd_one(int d) { return 0x1e6e1000 | (a64)d; }                         /* 1.0 */
static inline a64 a_frintid(int d, int n) { return 0x1e67c000 | (a64)n << 5 | (a64)d; }     /* rounding mode of FPCR */
static inline a64 a_fcvt_sd(int d, int n) { return 0x1e624000 | (a64)n << 5 | (a64)d; }     /* single from double */
static inline a64 a_fcvt_ds(int d, int n) { return 0x1e22c000 | (a64)n << 5 | (a64)d; }     /* double from single */
static inline a64 a_faddd(int d, int n, int m) { return a_rrr(0x1e602800, d, n, m); }
static inline a64 a_fsubd(int d, int n, int m) { return a_rrr(0x1e603800, d, n, m); }
static inline a64 a_fmuld(int d, int n, int m) { return a_rrr(0x1e600800, d, n, m); }
static inline a64 a_fdivd(int d, int n, int m) { return a_rrr(0x1e601800, d, n, m); }
/* d = a + n * m, a - n * m, -a - n * m, n * m - a */
static inline a64 a_fmaddd(int d, int n, int m, int a) { return a_rrr(0x1f400000, d, n, m) | (a64)a << 10; }
static inline a64 a_fmsubd(int d, int n, int m, int a) { return a_rrr(0x1f408000, d, n, m) | (a64)a << 10; }
static inline a64 a_fnmaddd(int d, int n, int m, int a) { return a_rrr(0x1f600000, d, n, m) | (a64)a << 10; }
static inline a64 a_fnmsubd(int d, int n, int m, int a) { return a_rrr(0x1f608000, d, n, m) | (a64)a << 10; }
static inline a64 a_fcmpd(int n, int m) { return 0x1e602000 | (a64)m << 16 | (a64)n << 5; }       /* quiet */
static inline a64 a_fcmped(int n, int m) { return 0x1e602010 | (a64)m << 16 | (a64)n << 5; }      /* signals on any NaN */
static inline a64 a_fcseld(int d, int n, int m, int c) { return a_rrr(0x1e600c00, d, n, m) | (a64)c << 12; }
static inline a64 a_fmov_xd(int x, int d) { return 0x9e660000 | (a64)d << 5 | (a64)x; }      /* bits of a double to X */
static inline a64 a_fmov_dx(int d, int x) { return 0x9e670000 | (a64)x << 5 | (a64)d; }
static inline a64 a_fmov_ws(int w, int s) { return 0x1e260000 | (a64)s << 5 | (a64)w; }
static inline a64 a_fmov_sw(int s, int w) { return 0x1e270000 | (a64)w << 5 | (a64)s; }
static inline a64 a_scvtf_dw(int d, int w) { return 0x1e620000 | (a64)w << 5 | (a64)d; }     /* double from int32 */
static inline a64 a_fcvtzs_wd(int w, int d) { return 0x1e780000 | (a64)d << 5 | (a64)w; }    /* to int32, saturating */
static inline a64 a_ldrd(int t, int n, int off) { return a_mem(0xfd400000, t, n, off / 8); }
static inline a64 a_strd(int t, int n, int off) { return a_mem(0xfd000000, t, n, off / 8); }
static inline a64 a_ldrs(int t, int n, int off) { return a_mem(0xbd400000, t, n, off / 4); }
static inline a64 a_strs(int t, int n, int off) { return a_mem(0xbd000000, t, n, off / 4); }
static inline a64 a_stpd(int t, int t2, int n, int off) { return a_pair(0x6d000000, t, t2, n, off); }
static inline a64 a_ldpd(int t, int t2, int n, int off) { return a_pair(0x6d400000, t, t2, n, off); }
static inline a64 a_mrs_fpsr(int t) { return 0xd53b4420 | (a64)t; }
static inline a64 a_msr_fpsr(int t) { return 0xd51b4420 | (a64)t; }
static inline a64 a_mrs_fpcr(int t) { return 0xd53b4400 | (a64)t; }
static inline a64 a_msr_fpcr(int t) { return 0xd51b4400 | (a64)t; }

/* More of the integer set, 64 bits */
static inline a64 a_orrx(int d, int n, int m) { return a_rrr(0xaa000000, d, n, m); }
static inline a64 a_andx(int d, int n, int m) { return a_rrr(0x8a000000, d, n, m); }
static inline a64 a_orrx_lsl(int d, int n, int m, int amount) { return a_sh(0xaa000000, d, n, m, A_LSL, amount); }
static inline a64 a_lslxi(int d, int n, int s) { return a_ubfmx(d, n, (64 - s) & 63, 63 - s); }
static inline a64 a_ubfxx(int d, int n, int lsb, int width) { return a_ubfmx(d, n, lsb, lsb + width - 1); }
static inline a64 a_cselx(int d, int n, int m, int c) { return a_rrr(0x9a800000, d, n, m) | (a64)c << 12; }
static inline a64 a_cbzx(int t, int off) { return 0xb4000000 | ((a64)off & 0x7ffff) << 5 | (a64)t; }
static inline a64 a_tbnzx(int t, int bit, int off)         /* bits 32..63 */
{
    return 0xb7000000 | (a64)(bit - 32) << 19 | ((a64)off & 0x3fff) << 5 | (a64)t;
}

#endif
