/* SPDX-License-Identifier: MPL-2.0
 * Optional CM4 boot trace. Separate from the disk bounce buffer and V3D.
 * Producer is BE. Each sampled PC is one atomic word, not a crash dump. */
#pragma once
#include "disk-slot.h"
enum { E6_BASE=0x68231800u, E6_COUNT=32 };
_Static_assert((NV4_INFO+5)*4 <= E6_BASE-0x68230000u, "NVMe overlap");
_Static_assert(E6_BASE+4*(1+E6_COUNT)<=0x68232000u,"V3D overlap");
static inline void e6_sample(volatile unsigned *ring,unsigned n,unsigned pc){
    ring[1+((n-1)%E6_COUNT)]=pc;
    __atomic_store_n(ring,n,__ATOMIC_RELEASE);
}
