/* SPDX-License-Identifier: MPL-2.0
 * Two independent SPSC queues. Byte cursor and big-endian wire sizes.
 * Only CPU0 touches the real GEM descriptors. */
#pragma once
#include <stdint.h>
enum { FRAME_SIZE=1514, FRAME_COUNT=64 };
struct Frame {uint8_t hi,lo,data[FRAME_SIZE];};
struct Fifo {uint8_t head,tail;struct Frame frames[FRAME_COUNT];};
#ifdef DIRECT_WIFI
#include "../../../Hardware/wifi/direct.h"
#endif
struct DirectNet {
    uint8_t mac[6],link,ready,enabled,has_ip;
    uint32_t mon[8];
    struct Fifo tx,rx;
#ifdef DIRECT_WIFI
    struct RadioBox radio;
#endif
#ifdef D22
    uint32_t wakes;
#endif
};
#define LINK_PA 0x68400000u
static inline unsigned frame_size(const struct Frame *f){return 256u*f->hi+f->lo;}
static inline struct Frame *reserve_frame(struct Fifo *q){
    return (uint8_t)(q->head-__atomic_load_n(&q->tail,__ATOMIC_ACQUIRE))>=FRAME_COUNT?
        0:&q->frames[q->head%FRAME_COUNT];
}
static inline void commit_frame(struct Fifo *q,unsigned n){
    struct Frame *f=&q->frames[q->head%FRAME_COUNT];
    f->hi=n>>8;f->lo=n;
    __atomic_store_n(&q->head,q->head+1,__ATOMIC_RELEASE);
}
static inline struct Frame *peek_frame(struct Fifo *q){
    return q->tail==__atomic_load_n(&q->head,__ATOMIC_ACQUIRE)?0:&q->frames[q->tail%FRAME_COUNT];
}
static inline void release_frame(struct Fifo *q){
    __atomic_store_n(&q->tail,q->tail+1,__ATOMIC_RELEASE);
}
