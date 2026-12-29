/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
#include <stdbool.h>

enum rp_stage { HOLD, IDENTIFY, PROGRAM, ARM_RX, RELEASE, FENCE, QUIESCE };
enum rp_error { RP_OK, RP_SETUP, RP_PROTOCOL, RP_TIMEOUT, RP_RANGE, RP_OFFLINE };
enum { RP_WORDS=4096 };
/* Single owner. Backend operations must have their own bounded deadlines.
 * HOLD disables split traffic. QUIESCE must also stop DMA and both SMs. */
struct rp_io {
    void *ctx;
    bool (*stage)(void*,enum rp_stage);
    bool (*mail)(void*,uint8_t *packet,unsigned response_bytes);
    bool (*send)(void*,const uint32_t *words,unsigned count);
    bool (*poll)(void*,unsigned next_slot);
    volatile uint32_t *ring; /* little endian, DMA coherent */
};
struct rp_link {
    struct rp_io io;
    unsigned base,pos,seq,status,failed_at;
    bool active,unsafe;
};
/* Zero initialize before first use. A failed QUIESCE requires backend reset. */
enum rp_error rp_start(struct rp_link *,struct rp_io);
enum rp_error rp_cycle(struct rp_link *,uint32_t addr,unsigned bytes,bool write,uint32_t *data);
void rp_stop(struct rp_link *);

/* Bytes confirmed before an error. A failed write may have reached the device. */
enum rp_error rp_block(struct rp_link *,uint32_t addr,uint8_t *data,unsigned len,
                       bool write,unsigned *confirmed);
