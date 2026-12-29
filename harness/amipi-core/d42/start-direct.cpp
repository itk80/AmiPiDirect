// SPDX-License-Identifier: MPL-2.0
#include "ppc/machine.h"                        // in place of src/ppc/start.cpp: this machine starts in the kernel
using namespace Emu68::PPC;
static struct { uint64_t engine[PPC_OWN_PRIVATE / 8]; PPCState state; } box;
static_assert(__builtin_offsetof(PPCState, INT) == 416);        // where host.c sets the two interrupts
extern "C" {
void direct_poll(PPCState *, uint32_t);         // starts the timers of the machine
unsigned direct_sr(PPCState *ctx, unsigned i) { return i == 16 ? ctx->SDR1 : ctx->SR[i]; }
void InitPPC(void) {}
void StartupPPC(void)
{
    box.state.MSR = MSR_IP;
    box.state.PC = 0x4480db80;
    ppc_own_ctx = &box.state;
    PPCMMUInit(ppc_own_ctx);
    direct_poll(ppc_own_ctx, box.state.PC);
    PPCMainLoopOwn(ppc_own_ctx);
}
}
static_assert(__builtin_offsetof(PPCState, INT.EXT)==418);
static_assert(__builtin_offsetof(PPCState, INT.DEC)==420);
static_assert(__builtin_offsetof(decltype(box), state)==PPC_OWN_PRIVATE);
