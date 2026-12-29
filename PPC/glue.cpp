/*
    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

/*
    The own PowerPC engine (src/ppc) in this firmware: the loop around ppc_run(), the delivery of exceptions,
    and the instructions of the machine, which the engine leaves to the platform. Built with PPC_ENGINE_OWN=1.

    The engine keeps the guest registers in ARM registers only while translated code runs; whenever this file
    runs, the whole state is in PPCState. The MMU (PPC_MMU.cpp), the bridge and the board model are used as
    they are.

    Limit: the diagnostics of the bridge that hook single addresses (watch, halt, break) are not called; the
    68k hypercall and the instruction counter are not there. An event of the bridge reaches translated code
    through ppc_own_kick(), which the board model calls. Limit: a bridge whose other side is not the board
    model (the M4 bench) has nobody to call it, and its events wait until the engine comes back.
*/

#include "config.h"

#if PPC_ENGINE_OWN

#include <stdint.h>
#include <stddef.h>
#include "machine.h"
#include "ppc_diagnostics.h"

extern "C" {
#include "support.h"
#include "devicetree.h"
#include "globals.h"
#include "ppc_bridge.h"
#define PPC_NO_LIBC_DECLS
#include "ppc.h"
}

namespace Emu68 {
namespace PPC {

/* The engine's own bytes sit in front of PPCState and the two views agree on every field the engine uses */
static_assert(PPC_PRIVATE == PPC_OWN_PRIVATE, "PPC_OWN_PRIVATE");
#define SAME(f, F) static_assert(offsetof(struct ppc_state, f) == PPC_PRIVATE + offsetof(PPCState, F), #F)
SAME(gpr, GPR); SAME(cr, CR); SAME(xer, XER); SAME(lr, LR); SAME(ctr, CTR); SAME(pc, PC); SAME(fpscr, FPSCR);
SAME(fpr, FPR); SAME(events, INT64); SAME(msr, MSR); SAME(srr0, SRR0); SAME(srr1, SRR1); SAME(sprg, SPRG);
SAME(dar, DAR); SAME(dsisr, DSISR);
#undef SAME

#if PPC_VIRTUAL_DEC
using Emit::writeDEC;
#endif

static inline struct ppc_state *engine(PPCState *ctx) { return (struct ppc_state *)((uint8_t *)ctx - PPC_PRIVATE); }
static intptr_t exec_delta;
PPCState *ppc_own_ctx;

#if PPC_BRIDGE
uint32_t ppc_vector_counts[32];   /* exceptions taken, by vector: the console's status lines print them */
#endif

/* SRR0, SRR1, the new MSR and the vector: the same for every exception */
static void enter(PPCState *ctx, uint32_t vector, uint32_t srr1_bits, uint32_t srr0)
{
#if PPC_BRIDGE
    ppc_vector_counts[(vector >> 8) & 31]++;
#endif
    ctx->SRR0 = srr0;
    ctx->SRR1 = (ctx->MSR & 0xffff) | srr1_bits;
    ctx->MSR &= MSR_IP | MSR_ILE | MSR_ME;
    if (vector >= 0x1000 && vector <= 0x1200) ctx->MSR |= MSR_TGPR;
    ctx->PC = vector | ((ctx->MSR & MSR_IP) ? 0xfff00000u : 0);
}

static uint32_t tbMul()
{
    static uint32_t mul;
    if (!mul) {
        mul = dt_get_property_value_u32(dt_find_node("/emu68"), "ppc-tb-mul", 1, 0);
        if (!mul) mul = 1;
    }
    return mul;
}
static inline uint64_t timer() { uint64_t t; __asm__ volatile("mrs %0, CNTPCT_EL0" : "=r"(t)); return t * tbMul(); }
static inline uint64_t timeBase(PPCState *ctx) { return timer() + (((uint64_t)ctx->TBW[0] << 32) + ctx->TBW[1]); }

static uint32_t *plainSPR(PPCState *ctx, uint32_t spr)
{
    if (spr >= 528 && spr <= 535) return &ctx->IBAT[spr - 528];
    if (spr >= 536 && spr <= 543) return &ctx->DBAT[spr - 536];
    if (spr >= 272 && spr <= 279) return &ctx->SPRG[spr - 272];
    switch (spr) {
        case 18: return &ctx->DSISR;    case 19: return &ctx->DAR;      case 25: return &ctx->SDR1;
        case 26: return &ctx->SRR0;     case 27: return &ctx->SRR1;     case 282: return &ctx->EAR;
        case 944: return &ctx->BASEREG; case 976: return &ctx->DMISS;   case 977: return &ctx->DCMP;
        case 978: return &ctx->HASH1;   case 979: return &ctx->HASH2;   case 980: return &ctx->IMISS;
        case 981: return &ctx->ICMP;    case 982: return &ctx->RPA;     case 1008: return &ctx->HID0;
        case 1009: return &ctx->HID1;   case 1010: return &ctx->IABR;
    }
    return nullptr;
}

static void mmuOp(PPCState *ctx, uint8_t op, uint32_t arg)
{
    ctx->MMU_ARG = arg;
    PPCMMUOp(ctx, op);
}

/* An instruction the engine left to the platform. The state is complete; PC is the instruction. */
static void systemInstruction(PPCState *ctx, uint32_t op)
{
    const uint32_t pc = ctx->PC, rt = (op >> 21) & 31, ra = (op >> 16) & 31, rb = (op >> 11) & 31;
    const uint32_t xo = (op >> 1) & 0x3ff, spr = ((op >> 16) & 31) | ((op >> 6) & 0x3e0);
    const bool user = ctx->MSR & MSR_PR;
    enum { ILLEGAL = 0x00080000, PRIVILEGED = 0x00040000, TRAP = 0x00020000 };
    uint32_t cause = ILLEGAL;

    if ((op >> 26) == 3 || ((op >> 26) == 31 && xo == 4 && !(op & 1))) {       /* twi, tw */
        const uint32_t a = ctx->GPR[ra], b = (op >> 26) == 3 ? (uint32_t)(int32_t)(int16_t)op : ctx->GPR[rb];

        if (((rt & 16) && (int32_t)a < (int32_t)b) || ((rt & 8) && (int32_t)a > (int32_t)b) || ((rt & 4) && a == b)
            || ((rt & 2) && a < b) || ((rt & 1) && a > b)) {
            static uint32_t shown;
            if (shown++ < 8) kprintf("[PPC] trap: %08x at %08x, MSR %08x\n", op, pc, ctx->MSR);
            return enter(ctx, 0x700, TRAP, pc);
        }
        ctx->PC = pc + 4;
        return;
    }

    if (op == 0x4c000064) {                                     /* rfi */
        if (user) return enter(ctx, 0x700, PRIVILEGED, pc);
        /* MSR[16-31] from SRR1 without the two reserved bits; POW, TGPR and ILE are cleared */
        ctx->MSR = ctx->SRR1 & 0xff73;
        ctx->PC = ctx->SRR0 & ~3u;
        return;
    }

    if ((op >> 26) == 31 && !(op & 1)) switch (xo)
    {
        case 146:                                               /* mtmsr: all 603e bits but POW */
            if (op & 0x001ff800) break;
            if (user) { cause = PRIVILEGED; break; }
            ctx->MSR = ctx->GPR[rt] & 0x0003ff73;
            ctx->PC = pc + 4;
            return;

        case 83:                                                /* mfmsr reaches here in user mode only */
            cause = PRIVILEGED;
            break;

        case 371:                                               /* mftb */
            if (spr != 268 && spr != 269) break;
            ctx->GPR[rt] = spr == 268 ? (uint32_t)timeBase(ctx) : (uint32_t)(timeBase(ctx) >> 32);
            ctx->PC = pc + 4;
            return;

        case 339:                                               /* mfspr */
            if (spr == 268 || spr == 269) ctx->GPR[rt] = spr == 268 ? (uint32_t)timeBase(ctx) : (uint32_t)(timeBase(ctx) >> 32);
            else if (!(spr & 0x10)) break;                      /* no such register for a program */
            else if (user) { cause = PRIVILEGED; break; }
            else if (spr == 287) ctx->GPR[rt] = PPC_SYSTEM_PVR;
            else if (spr == 22) {                               /* DEC */
#if PPC_VIRTUAL_DEC
                ctx->GPR[rt] = ctx->dec.bias - (uint32_t)timer();
#else
                uint64_t left;
                __asm__ volatile("mrs %0, CNTP_TVAL_EL0" : "=r"(left));
                ctx->GPR[rt] = (uint32_t)left * tbMul();
#endif
            }
            else if (uint32_t *reg = plainSPR(ctx, spr)) ctx->GPR[rt] = *reg;
            /* a register the 603e does not have: rD stays */
            ctx->PC = pc + 4;
            return;

        case 467: {                                             /* mtspr */
            const uint32_t value = ctx->GPR[rt];

            if (!(spr & 0x10)) break;
            if (user) { cause = PRIVILEGED; break; }
            ctx->PC = pc + 4;
            if (spr == 22) {                                    /* DEC: unsigned, 0x80000000 is a long time */
#if PPC_VIRTUAL_DEC
                writeDEC(ctx, value);
#else
                uint64_t now;
                __asm__ volatile("mrs %0, CNTPCT_EL0" : "=r"(now));
                __asm__ volatile("msr CNTP_CVAL_EL0, %0; msr CNTP_CTL_EL0, %1" :: "r"(now + value / tbMul()), "r"(1ULL));
#endif
            }
            else if (spr >= 528 && spr <= 543) {                /* BAT: the reserved bits read back as zero */
                *plainSPR(ctx, spr) = value & ((spr & 1) ? 0xfffe007b : 0xfffe1fff);
                mmuOp(ctx, MMU_OP_BAT, value);
            }
            else if (spr == 284 || spr == 285) {                /* TBL, TBU: the other half stays */
                uint64_t tb = timeBase(ctx);
                tb = spr == 284 ? (tb & 0xffffffff00000000ull) | value : (tb & 0xffffffffull) | ((uint64_t)value << 32);
                tb -= timer();
                ctx->TBW[0] = (uint32_t)(tb >> 32); ctx->TBW[1] = (uint32_t)tb;
            }
            else if (uint32_t *reg = plainSPR(ctx, spr)) *reg = value;
            return;
        }

        case 210: case 242: case 595: case 659: {               /* mtsr, mtsrin, mfsr, mfsrin */
            const bool indirect = xo == 242 || xo == 659, store = xo == 210 || xo == 242;
            const uint32_t seg = indirect ? ctx->GPR[rb] >> 28 : ra & 15;

            if (op & (indirect ? 0x001f0000 : 0x0010f800)) break;
            if (user) { cause = PRIVILEGED; break; }
            ctx->PC = pc + 4;
            if (store) { ctx->SR[seg] = ctx->GPR[rt]; mmuOp(ctx, MMU_OP_SR, seg); }
            else ctx->GPR[rt] = ctx->SR[seg];
            return;
        }

        case 306: case 978: case 1010: case 566:                /* tlbie, tlbld, tlbli, tlbsync */
            if (op & (xo == 566 ? 0x03fff800 : 0x03ff0000)) break;
            if (user) { cause = PRIVILEGED; break; }
            ctx->PC = pc + 4;
            if (xo != 566) mmuOp(ctx, xo == 306 ? MMU_OP_TLBIE : xo == 978 ? MMU_OP_TLBLD : MMU_OP_TLBLI, ctx->GPR[rb]);
            return;

        case 20:                                                /* lwarx comes here when its address is not a word's */
            ctx->DAR = (ra ? ctx->GPR[ra] : 0) + ctx->GPR[rb];
            ctx->DSISR = (((op >> 1) & 3) << 15) | (((op >> 6) & 1) << 14) | (((op >> 7) & 15) << 10) | (rt << 5) | ra;
            return enter(ctx, 0x600, 0, pc);

        case 533: case 661: case 310: case 438:                 /* lswx, stswx, eciwx, ecowx: the MMU does them */
            ctx->PC = pc + 4;
            mmuOp(ctx, MMU_OP_STRING, op);
            return;

        case 982:                                               /* icbi: the code of that page is translated again */
            ppc_drop_page((ra ? ctx->GPR[ra] : 0) + ctx->GPR[rb]);
            ctx->PC = pc + 4;
            return;

        case 470:                                               /* dcbi */
            if (user) { cause = PRIVILEGED; break; }
            ctx->PC = pc + 4;
            return;
    }

    /* The first of each kind go to the console: an instruction the engine lacks shows up here */
    {
        static uint32_t shown[2];
        const int k = cause != ILLEGAL;
        if (shown[k]++ < 8)
            kprintf("[PPC] %s: %08x at %08x, MSR %08x\n", k ? "privileged instruction" : "no such instruction", op, pc, ctx->MSR);
    }
    enter(ctx, 0x700, cause, pc);
}

/* What waits in the event word: at most one exception is taken, by priority */
static void events(PPCState *ctx)
{
    uint32_t vector = 0, srr1_bits = 0;

    if (ctx->INT.MMU) ctx->INT.MMU = 0;                          /* the old translator's request; nothing sets it here */

    if (ctx->INT.FAULT) {                                        /* of the instruction at PC, so before the interrupts */
        ctx->INT.FAULT = 0;
        vector = ctx->FAULT_VEC;
        srr1_bits = ctx->FAULT_SRR1;
        if (vector >= 0x1000) srr1_bits |= ctx->CR & 0xf0000000; /* a TLB miss saves CR0 in SRR1 */
    }
    else if (ctx->INT.EXT) {
        if (ctx->MSR & MSR_EE) {
            vector = 0x500;
#if !PPC_BRIDGE
            ctx->INT.EXT = 0;                                    /* with the bridge it is a level the board lowers */
#endif
        }
    }
    else if (ctx->INT.DEC && (ctx->MSR & MSR_EE)) {
        ctx->INT.DEC = 0;
        vector = 0x900;
    }

    if (vector) enter(ctx, vector, srr1_bits, ctx->PC);
}

/* A bridge event is waiting. A byte of its own in the event word: a plain store from any core is enough. */
extern "C" void ppc_own_kick(void)
{
    if (ppc_own_ctx) ppc_own_ctx->INT.ARM = 1;
}

void PPCMainLoopOwn(PPCState *ctx)
{
    struct ppc_state *st = engine(ctx);
    union { uint8_t byte[8]; uint64_t word; } maskable = {};
    maskable.byte[offsetof(PPCState, INT.EXT) - offsetof(PPCState, INT64)] = 0xff;
    maskable.byte[offsetof(PPCState, INT.DEC) - offsetof(PPCState, INT64)] = 0xff;

    exec_delta = 0x0000001000000000LL;
    ppc_init(globals.ppc_jit_virt_base,
             dt_get_property_value_u32(dt_find_node("/emu68"), "ppc-jit-size", 0, FALSE) << 20, exec_delta);
    kprintf("[PPC] own engine\n");

    for (;;)
    {
#if PPC_BRIDGE
        ctx->INT.ARM = 0;                       /* before the look: a kick that comes later brings us back */
        if (PPCBridgeEventPending()) PPCBridgeEvents(ctx);
#endif
        if (ctx->INT64) events(ctx);
#if PPC_BOARD
        uint64_t now;                           /* a sign of life, for the console and the black box */
        __asm__ volatile("mrs %0, CNTPCT_EL0" : "=r"(now));
        __atomic_store_n(&ppc_heartbeat.pc, ctx->PC, __ATOMIC_RELAXED);
        __atomic_store_n(&ppc_heartbeat.msr, ctx->MSR, __ATOMIC_RELAXED);
        __atomic_store_n(&ppc_heartbeat.ticks, now, __ATOMIC_RELEASE);
#endif

        /* MSR changed (mtmsr, rfi, exception): the shadows of r0-r3 and the address space */
        if ((ctx->MSR ^ ctx->MSR_APPLIED) & (MSR_IR | MSR_DR | MSR_PR | MSR_TGPR)) {
            if ((ctx->MSR ^ ctx->MSR_APPLIED) & MSR_TGPR)
                for (int i = 0; i < 4; i++) { uint32_t t = ctx->GPR[i]; ctx->GPR[i] = ctx->TGPR[i]; ctx->TGPR[i] = t; }
            PPCMMUSelect(ctx);
            ctx->MSR_APPLIED = ctx->MSR;
        }

        /* The external interrupt and the decrementer wait for MSR[EE]; until then they do not stop the engine */
        st->event_mask = (ctx->MSR & MSR_EE) ? ~0ull : ~maskable.word;
        const int why = ppc_run(st);

        if (why == PPC_EXIT_SC) enter(ctx, 0xc00, 0, ctx->PC);
        else if (why == PPC_EXIT_NOFP) enter(ctx, 0x800, 0, ctx->PC);
        else if (why == PPC_EXIT_SYSTEM) systemInstruction(ctx, (uint32_t)st->exit_arg);
    }
}

} // PPC
} // Emu68

/* What the engine asks of the platform */
extern "C" int ppc_plat_fetch_open(struct ppc_state *st, uint32_t pc)
{
    return Emu68::PPC::PPCMMUFetch((Emu68::PPC::PPCState *)((uint8_t *)st + PPC_PRIVATE), pc);
}
extern "C" uint32_t ppc_plat_fetch(uint32_t pc) { return PPC_FETCH32(pc); }
extern "C" void ppc_plat_fetch_close(struct ppc_state *st)
{
    Emu68::PPC::PPCMMUSelect((Emu68::PPC::PPCState *)((uint8_t *)st + PPC_PRIVATE));
}
extern "C" void ppc_plat_flush(void *start, void *end)
{
    const uint32_t length = (uint32_t)((uintptr_t)end - (uintptr_t)start);

    arm_flush_cache((uintptr_t)start - Emu68::PPC::exec_delta, length);
    arm_icache_invalidate((uintptr_t)start, length);
}

#endif /* PPC_ENGINE_OWN */
