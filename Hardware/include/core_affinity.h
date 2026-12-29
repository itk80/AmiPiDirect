/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
/* BCM2711: Aff0. BCM2712: Aff1. Only a single four-core cluster is supported. */
static inline unsigned direct_cpu_id(uint64_t mpidr)
{
#ifdef CORE_2711
    return mpidr & 0xffu;
#else
    return (mpidr >> 8) & 0xffu;
#endif
}
