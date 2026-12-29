/*
    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

/* The start of the PPC core in this firmware, and its timer interrupt, with the own engine */

#include "config.h"

#if PPC_ENGINE_OWN

#include "machine.h"
#include "ppc_diagnostics.h"
extern "C" {
#include "support.h"
#include "devicetree.h"
#include "globals.h"
#include "spinlock.h"
#include "intc.h"
#include "M68k.h"
}

using namespace Emu68::PPC;

/* The 68k side releases it when the PPC may run; with the bridge the board model decides instead */
extern "C" { spinlock_t PPCStart; }
extern struct M68KState * volatile __m68k_state;
uint32_t ppc_boot_addr;         /* without the PiStorm: the program start.c loaded, for the reset code in CTR */

extern "C" void InitPPC(void) { PPCStart.lock = 1; }

extern "C" void StartupPPC(void)
{
    static struct { uint64_t engine[PPC_OWN_PRIVATE / 8]; struct PPCState state; } box;     /* zero, as all of .bss */
    struct PPCState &ppc = box.state;

    ppc.MSR = MSR_IP;
    ppc.PC = 0xfff00100;                        /* the reset vector */
    ppc_own_ctx = &ppc;

#if PPC_BOARD
    __atomic_store_n(&ppc_diagnostic_msr, &ppc.MSR, __ATOMIC_RELEASE);
#endif
#if PPC_BRIDGE
    PPCBridgeInit(&ppc);
#else
    kprintf("[PPC] Waiting for startup\n");
    spinlock_acquire(&PPCStart);
    ppc.CTR = ppc_boot_addr;    /* Limit: the frame buffer is not passed in r3-r6 as the old translator does */
#endif
    PPCMMUInit(&ppc);

    if (gic_available()) {                      /* the decrementer is the core's physical timer */
        gic_local_init();
        gic_set_priority(GIC_PPI_NPTIMER, 0x80);
        gic_irq_eanble(GIC_PPI_NPTIMER);
    }
    __asm__ volatile("msr daifclr, #7");

    if (__m68k_state) __m68k_state->PPC_EE_FLAG = &ppc.INT.EXT;     /* how a 68k without the bridge interrupts the PPC */

    PPCMainLoopOwn(&ppc);
}

/* From the interrupt handler of the ARM, on the PPC core */
extern "C" void PPCReportInterrupt(int vector)
{
    struct PPCState *ctx = GET_HOST_CTX();

    if (!ctx) return;
    if (vector == 0x500) { ctx->INT.EXT = 1; return; }
    if (vector != 0x900) return;
#if PPC_VIRTUAL_DEC
    if (!ctx->dec.scale) return;
    uint64_t now;
    __asm__ volatile("mrs %0, CNTPCT_EL0" : "=r"(now));
    if (ctx->dec.expire(now)) ctx->INT.DEC = 1;
    __asm__ volatile("msr CNTP_CVAL_EL0, %0; msr CNTP_CTL_EL0, %1; isb" :: "r"(ctx->dec.deadline), "r"(1ull) : "memory");
#else
    ctx->INT.DEC = 1;
#endif
}

#if PPC_VIRTUAL_DEC
/* mtdec. The timer interrupt waits meanwhile, or a deadline that passes now would be lost. */
void Emu68::PPC::Emit::writeDEC(struct PPCState *ctx, uint32_t value)
{
    const uint32_t mul = dt_get_property_value_u32(dt_find_node("/emu68"), "ppc-tb-mul", 1, 0);
    uint64_t flags, now;

    __asm__ volatile("mrs %0, DAIF; msr daifset, #3; isb; mrs %1, CNTPCT_EL0" : "=r"(flags), "=r"(now) :: "memory");
    if (ctx->dec.write(now, value, mul ? mul : 1)) ctx->INT.DEC = 1;
    __asm__ volatile("msr CNTP_CVAL_EL0, %0; msr CNTP_CTL_EL0, %1; isb; msr DAIF, %2"
                     :: "r"(ctx->dec.deadline), "r"(1ull), "r"(flags) : "memory");
}
#endif

#endif /* PPC_ENGINE_OWN */
