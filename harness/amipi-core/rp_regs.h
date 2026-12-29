/* SPDX-License-Identifier: MPL-2.0
 * D13: offsets from RP1 BAR1, including BAR2 mailbox at +0x40ff00.
 * Register protocol from emu68-pi5/src/bcm2712/support_bcm2712.c.
 * Read/write callbacks own LE MMIO conversion and device barriers.
 */
#pragma once
#include "rp1.h"
struct rp_regs {
    void *ctx;
    uint32_t (*read)(void *,unsigned);
    void (*write)(void *,unsigned,uint32_t);
    unsigned limit;
};
bool rp_mailbox(struct rp_regs *,uint8_t *,unsigned);
bool rp_dma_arm(struct rp_regs *,unsigned);
bool rp_dma_wait(struct rp_regs *,unsigned,unsigned);
