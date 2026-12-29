/*
    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

/*
    The PowerPC engine: what the rest of the firmware sees of it, and what it asks of the platform.
    The plan is research/jit-plan.md in the development repository. No header of Emu68 is used here.

    The guest is a 603e. The host runs AArch64 code with big-endian data, and translated code reaches guest
    memory at the guest's effective address: host address = effective address, zero extended. Which memory is
    there (real mode, the page tables of the guest) is the platform's business.

    The engine translates and runs the instructions of a program. Everything that belongs to the machine around
    it (MSR, most special registers, segment registers, the TLB, exceptions, time) is the platform's: the engine
    stops with the instruction word and the platform does it.
*/

#ifndef PPC_H
#define PPC_H

#include <stdint.h>

struct ppc_state {
    /* The engine's own, PPC_PRIVATE bytes */
    uint64_t exit_arg;          /* set by translated code on its way out, see ppc_run() */
    void *jcache;               /* guest address to code, for indirect branches */
    uint32_t reserve, reserve_addr;     /* lwarx / stwcx. */
    uint32_t mode;              /* PPC_MODE_ bits the running blocks were translated for */
    uint32_t fp_ready;
    uint64_t event_mask;        /* the bits of events that count now; the platform keeps it */
    /* What FPSCR[FPRF] is, while the engine is not running: the last result that sets it, and what kind of
       result that is (see fp_sync()). Translated code has both in registers. */
    uint64_t fp_last[2];
    uint32_t fp_live, spare32;  /* the floating-point registers are in ARM registers: MSR[FP] was set on the way in */
    uint64_t spare[4];

    /* The guest. The order is that of the firmware's PPCState, which follows the engine's own bytes */
    uint32_t gpr[32];
    uint32_t cr, xer, lr, ctr, pc;
    uint32_t fpscr;
    uint64_t fpr[32];
    uint64_t tb_offset;
    uint64_t events;            /* a bit of event_mask set: leave translated code at the next backward or indirect branch */
    uint32_t msr, srr0, srr1, sprg[8], dar, dsisr;
};

#define PPC_PRIVATE 96           /* bytes in front of the guest's part */

enum { PPC_MODE_IR = 1, PPC_MODE_PR = 2 };      /* from MSR[IR] and MSR[PR] */

/* Why ppc_run() came back. pc is the instruction to go on with unless said otherwise. */
enum {
    PPC_EXIT_EVENT = 1,         /* an event that counts, or the platform could not open the code at pc */
    PPC_EXIT_SC,                /* sc; pc is the instruction after it */
    PPC_EXIT_SYSTEM,            /* an instruction for the platform at pc; exit_arg is its word */
    PPC_EXIT_NOFP,              /* a floating-point instruction at pc while MSR[FP] is clear */
};

void ppc_init(void *code, uint32_t code_bytes, intptr_t exec_delta);
int ppc_run(struct ppc_state *st);      /* MSR[IR] and MSR[PR] must not change behind its back: it reads them once */
void ppc_flush_all(void);               /* forget every translation */
void ppc_drop_page(uint32_t address);   /* forget the translations made from one 4 KiB page of guest code */
/* The same for every page whose number ends in these five bits: a 603 tlbie names such a class, and so does
   the replacement of an instruction TLB entry. Limit: the blocks are translated again even when the code is
   the same; a comparison of the guest words could keep them. */
void ppc_drop_class(unsigned tlb_class);

/* For the platform's handler of memory faults: is this address in translated code, and of which instruction?
   If so, the handler may put PPC_EXIT_EVENT into x0 and continue at ppc_fault_exit() instead: the guest
   registers are then written to the state block as they were before that instruction. */
int ppc_locate(const void *exec_address, uint32_t *guest_pc);
void *ppc_fault_exit(void);

/* What the engine has been doing, for measurements: only in a build with -DPPC_COUNTERS=1. Read from the core the
   engine runs on, or live with numbers that do not belong to one moment. All of it counts from ppc_init(). */
#if PPC_COUNTERS
enum { PPC_FLUSH_ASKED, PPC_FLUSH_CODE, PPC_FLUSH_BLOCKS, PPC_FLUSH_LINKS, PPC_FLUSH_REASONS };
struct ppc_counters {
    uint32_t flushes[PPC_FLUSH_REASONS];    /* by reason: ppc_flush_all(), or which of the three pools was full */
    uint32_t translated;                    /* blocks made */
    uint32_t again;                         /* of these, made before and lost since. Limit: a floor, see blocks.c */
    uint32_t max_words, max_blocks, max_links;      /* the most in use at once */
    uint32_t words, blocks, links;          /* how much there is */
};
void ppc_count(struct ppc_counters *to);
/* For a watch or a profile: the guest instruction an ARM address stands for, and its word as it was translated. Guest
   memory is not touched, so any handler on the engine's core may ask. 0: unavailable, *pc and *op stay (the address
   is in the engine's stubs, in the code that asks for a branch's target, or not in translated code at all). */
int ppc_sample(const void *exec_address, uint32_t *pc, uint32_t *op);
#endif

/* What the platform provides */
int ppc_plat_fetch_open(struct ppc_state *st, uint32_t pc);     /* make the page of pc readable; 0: it cannot */
uint32_t ppc_plat_fetch(uint32_t pc);                           /* one instruction of that page */
void ppc_plat_fetch_close(struct ppc_state *st);
void ppc_plat_flush(void *start, void *end);            /* new or changed code in [start, end): make it visible */
#ifndef PPC_NO_LIBC_DECLS
void *memset(void *, int, __SIZE_TYPE__);
void *memcpy(void *, const void *, __SIZE_TYPE__);
#endif

#endif
