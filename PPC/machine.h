/*
    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

/*
    The 603e around the own engine (ppc.h): its whole state and the functions of the MMU and of the bridge.
    With PPC_ENGINE_OWN this takes the place of include/PPC.h, the header of the translator that came with
    Emu68; nothing of that translator is compiled then. The names are those the MMU, the bridge and the board
    model use, so the same files serve both engines.
*/

#ifndef PPC_MACHINE_H
#define PPC_MACHINE_H

#include <stdint.h>
#include <stdarg.h>
#include "config.h"

/* AArch64 stage 1 descriptor bits, for the descriptors PPC_MMU.cpp gives to mmu_root_map(). */
#define MMU_NG          0x800           /* not global: tagged with the ASID */
#define MMU_ACCESS      0x400           /* access flag */
#define MMU_ISHARE      0x300           /* inner shareable */
#define MMU_READ_ONLY   0x080
#define MMU_ATTR(x)     (((x) & 7) << 2)    /* index into MAIR_EL1 */
#define MMU_ATTR_CACHED MMU_ATTR(1)
#if PPC_VIRTUAL_DEC
#include <emu68/ppc/decrementer.hpp>
#endif

#if !PPC_SYSTEM_MODE
#error "the own engine runs a system-mode guest (PPC_SYSTEM_MODE=1)"
#endif
#if PPC_M68K_HCALL || PPC_FAST_INDIRECT || PPC_BRIDGE_LOOP_POLL || PPC_BRIDGE_INLINE || PPC_IRQ_TIMING || PPC_PERF
#error "PPC_M68K_HCALL, PPC_FAST_INDIRECT, PPC_BRIDGE_LOOP_POLL, PPC_BRIDGE_INLINE, PPC_IRQ_TIMING and PPC_PERF belong to the old translator"
#endif

namespace Emu68::PPC {

/* The engine's own bytes lie in front of this; up to DSISR the order is that of struct ppc_state (glue.cpp checks it) */
enum { PPC_OWN_PRIVATE = 96 };

struct PPCState
{
    /* what a program sees */
    uint32_t GPR[32];
    uint32_t CR, XER, LR, CTR, PC;
    uint32_t FPSCR;
    double FPR[32];
    uint64_t reserved;

    /* What waits, a byte each. Any core may store a byte; the engine looks at the whole word. */
    union {
        struct { volatile uint8_t ARM, ARM_err, EXT, RESET, DEC, FAULT, MMU; } INT;
        volatile uint64_t INT64;
    };

    /* exceptions */
    uint32_t MSR, SRR0, SRR1, SPRG[8], DAR, DSISR;
    uint32_t FAULT_VEC, FAULT_SRR1;     /* INT.FAULT: the vector of the memory exception and its bits of SRR1 */
    uint32_t ALIGN_DSISR;               /* for the MMU's alignment leg; the engine raises that exception itself */

    /* address translation; the BATs in the order of their SPR numbers, 528 and 536 on */
    uint32_t SR[16], SDR1, IBAT[8], DBAT[8];
    uint32_t DMISS, DCMP, HASH1, HASH2, IMISS, ICMP, RPA;
    uint32_t MMU_ARG;                   /* the operand of PPCMMUOp() */
    uint32_t MMU_ROOT;                  /* which of the trees is loaded */
    uint64_t MMU_TTBR[4];               /* real mode, data in supervisor mode, data in user mode, fetch window */

    /* other registers of the machine */
    uint32_t HID0, HID1, IABR, EAR, BASEREG;
    uint32_t TBW[2];                    /* the guest's time base minus the scaled timer of the ARM, high and low word */
    uint32_t TGPR[4];                   /* the r0-r3 not in use: the shadows, or the normal ones while MSR[TGPR] is set */
    uint32_t MSR_APPLIED;               /* the MSR the address space and r0-r3 are set up for */
    uint64_t INSN_COUNT;                /* Limit: not counted, for the bridge's status line */
#if PPC_VIRTUAL_DEC
    Decrementer dec;
#endif
};

enum : uint32_t {
    MSR_RI = 0x2, MSR_DR = 0x10, MSR_IR = 0x20, MSR_IP = 0x40, MSR_ME = 0x1000, MSR_FP = 0x2000, MSR_PR = 0x4000,
    MSR_EE = 0x8000, MSR_ILE = 0x10000, MSR_TGPR = 0x20000
};

/* The state of the one PPC core; valid from StartupPPC() on */
extern struct PPCState *ppc_own_ctx;
static inline struct PPCState *GET_HOST_CTX() { return ppc_own_ctx; }
void PPCMainLoopOwn(struct PPCState *ctx);

/* An instruction of the guest through the fetch window (PPCMMUFetch) */
#define PPC_FETCH32(address) (*(const uint32_t *)(uintptr_t)(address))

/* PPC_MMU.cpp */
enum { MMU_OP_TLBIE = 1, MMU_OP_TLBLD, MMU_OP_TLBLI, MMU_OP_SR, MMU_OP_BAT, MMU_OP_STRING, MMU_OP_DEC };
void PPCMMUInit(struct PPCState *ctx);
void PPCMMUOp(struct PPCState *ctx, uint8_t op);
bool PPCMMUFetch(struct PPCState *ctx, uint32_t pc);
bool PPCMMUPeek(struct PPCState *ctx, uint32_t ea, uint32_t *value);
void PPCMMUDescribe(struct PPCState *ctx, uint32_t ea);
#if PPC_VIRTUAL_DEC
namespace Emit { void writeDEC(struct PPCState *ctx, uint32_t value); }
#endif

/* The tree for the guest's data accesses follows MSR[DR] and MSR[PR] */
static inline void PPCMMUSelect(struct PPCState *ctx)
{
    const uint32_t root = ctx->MSR & MSR_DR ? (ctx->MSR & MSR_PR ? 2 : 1) : 0;

    if (root == ctx->MMU_ROOT) return;
    __asm__ volatile("msr TTBR0_EL1, %0; isb" :: "r"(ctx->MMU_TTBR[root]));
    ctx->MMU_ROOT = root;
}

/* PPC_Bridge.cpp */
void PPCBridgeInit(struct PPCState *ctx);
bool PPCBridgeEventPending();
void PPCBridgeEvents(struct PPCState *ctx);
bool PPCBridgeHost(uint32_t pa, uint64_t *host, uint32_t *first, uint32_t *last);
void PPCBridgeBreak(struct PPCState *ctx);
bool PPCBridgeBreakAt(uint32_t srr0);
bool PPCBridgeWatchAt(uint32_t pc);
bool PPCBridgeHaltAt(uint32_t srr0);
void PPCBridgeHalt(struct PPCState *ctx);
void PPCBridgeWatch(struct PPCState *ctx, uint32_t pc);
void PPCBridgeWatchVector(struct PPCState *ctx, uint32_t vector);

} // Emu68::PPC

#endif
