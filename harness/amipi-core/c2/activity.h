/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
/* Private tail of the display control page. Each publisher owns one
 * cache line. All fields are BE, as seen by the monitor on CPU1. */
#define ACTIVITY4_PA 0x68201200u
struct Activity4 { uint64_t stamp; uint32_t cycles; uint32_t aga[8]; uint8_t pad[20]; };
_Static_assert(sizeof(struct Activity4)==64,"activity stride");
static inline uint32_t status4(const struct Activity4 *a,uint64_t now,uint64_t hz){
    uint32_t result=0x80000000u;
    for(unsigned i=0;i<4;i++){
        uint64_t stamp=__atomic_load_n(&a[i].stamp,__ATOMIC_ACQUIRE);
        /* A peer can publish between the counter read and this load. */
        if(!stamp || (now>stamp && now-stamp>2*hz))result|=1u<<i;
    }
    return result;
}
