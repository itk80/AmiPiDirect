/*
    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

/* Shared between the files of the engine: blocks, links between them, the code region, the register map. */

#ifndef PPC_ENGINE_H
#define PPC_ENGINE_H

#include "ppc.h"
#include "a64.h"

#ifndef PPC_MAX_BLOCKS
#define PPC_MAX_BLOCKS 65536
#endif
#ifndef PPC_MAX_LINKS
#define PPC_MAX_LINKS (PPC_MAX_BLOCKS * 3)
#endif
#define PPC_HASH (PPC_MAX_BLOCKS)       /* power of two */
#define PPC_PAGES 4096                  /* power of two */
#define PPC_JC_BITS 12
#ifndef PPC_BLOCK_INSNS
#define PPC_BLOCK_INSNS 256             /* guest instructions in one block, at most */
#endif
#define PPC_BLOCK_ROOM (PPC_BLOCK_INSNS * 96)    /* words of region one block may take */
#ifndef PPC_UNROLL
/* Limit: with 4 the unit tests pass and OS4 runs when it is switched on in the running system, but a cold start of
   OS4 on the CM4 stops now and then (2026-12-30; the loop at 0x0ff50790 of a system module was involved, its results
   checked and right). Off until that is understood. */
#define PPC_UNROLL 1                    /* times a short loop of one block is translated in a row; 1: not at all */
#endif
#define PPC_UNROLL_INSNS 8              /* the longest loop that is: its copies stay in reach of a tbz (32 KiB) */

struct ppc_link;

struct ppc_block {
    uint32_t pc, bytes;         /* guest code [pc, pc + bytes), inside one page; the low bits of pc are the mode */
    a64 *code;                  /* where to enter, as an address to execute */
    uint16_t *starts;           /* for each guest instruction, where its code begins, in words from code */
    uint32_t words;             /* length of the code */
    uint8_t loop, copies;       /* its first `loop` instructions are a loop translated `copies` times in a row (0: none);
                                   starts[] has an entry for each translation, in the order of the code */
#if PPC_COUNTERS
    uint32_t body;              /* of that, what stands for instructions: the rest asks for targets */
    uint32_t *ops;              /* the guest instructions, for ppc_sample() */
#endif
    struct ppc_block *hnext;    /* next with the same hash */
    struct ppc_block *pnext;    /* next made from the same class of guest pages */
    struct ppc_link *in;        /* branches of other blocks that jump straight here */
};

struct ppc_link {
    a64 *patch;                 /* the branch instruction, as an address to write */
    a64 *stub;                  /* where it goes while its target has no translation, as an address to write */
    uint32_t pc;                /* guest address it stands for, with the mode */
    struct ppc_block *to;       /* 0 while it goes to the stub */
    struct ppc_link *next;      /* next branch into the same block */
};

struct ppc_jc { uint32_t pc, zero; a64 *code; };

struct ppc_region {
    a64 *base, *end, *keep, *p; /* write addresses; [base, keep) survives a flush */
    intptr_t delta;             /* execution address minus write address, in bytes */
    uint32_t generation;        /* counts flushes */
};

extern struct ppc_region pb_region;
extern struct ppc_jc pb_jc[1 << PPC_JC_BITS];

/* Instruction words are little-endian whatever the order of data is */
static inline void pb_put(a64 *at, a64 w)
{
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    w = __builtin_bswap32(w);
#endif
    *at = w;
}
static inline a64 pb_get(const a64 *at)
{
    a64 w = *at;
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    w = __builtin_bswap32(w);
#endif
    return w;
}
static inline a64 *pb_exec(a64 *write) { return (a64 *)((char *)write + pb_region.delta); }

void pb_init(void *code, uint32_t bytes, intptr_t delta);
void pb_begin(void);                                    /* an empty store, its counters at zero */
void pb_reset(void);                                    /* drop everything after region.keep: asked for */
void pb_reset_full(void);                               /* the same because pb_room() says no */
struct ppc_block *pb_find(uint32_t pc);
struct ppc_block *pb_at(const a64 *exec);                /* the block whose code holds this address */
int pb_room(void);                                      /* a block of the largest size still fits */
struct ppc_block *pb_add(uint32_t pc, uint32_t bytes, a64 *code);
struct ppc_link *pb_link_new(a64 *patch, a64 *stub, uint32_t pc);
void pb_link(struct ppc_link *l, struct ppc_block *to);
void pb_drop_page(uint32_t address);
void pb_drop_class(uint32_t tlb_class);
void pb_jc_set(uint32_t pc, a64 *code);

/* Where guest registers live while translated code runs. -1: in the state block. */
enum { PPC_ST = 28, PPC_CR = 26, PPC_XER = 27, PPC_LR = 29, PPC_CTR = 30 };
extern const signed char ppc_gmap[32];
/* The same for the floating-point registers, in D registers; d0 to d5 are scratch. Two more D registers say what
   FPSCR[FPRF] is: PPC_FLAST holds the last result that sets it, PPC_FKIND (as a 32-bit integer) the PPC_FK_ bits.
   All of them are among d8-d15 and d19-d26: see ppc_fmap in engine.c. */
enum { PPC_FLAST = 25, PPC_FKIND = 26 };
extern const signed char ppc_fmap[32];
enum {
    PPC_FK_CC = 15,             /* a compare ran after that result: FPCC is this, C still describes the result */
    PPC_FK_SINGLE = 16,         /* the result is a single-precision one */
    PPC_FK_SET = 32,            /* FPRF is in fpscr, there is no result waiting (FPCC may still be) */
};

/* Addresses to execute, made once by engine.c */
struct ppc_stubs { a64 *enter, *exit, *exit_link, *lookup, *miss; };
extern struct ppc_stubs ppc_stubs;
/* Internal reasons, beside the PPC_EXIT_ ones. FP: an FPSCR instruction at pc, its word in exit_arg.
   FPRC: a record form has run, CR1 is due. */
enum { PPC_X_LINK = 16, PPC_X_LOOKUP, PPC_X_FP, PPC_X_FPRC };

_Static_assert(__builtin_offsetof(struct ppc_state, gpr) == PPC_PRIVATE, "PPC_PRIVATE");

struct ppc_block *ppc_translate(uint32_t pc);           /* pc with the mode; only while pb_room() */

#endif
