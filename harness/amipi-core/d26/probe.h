/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
struct Profile26 {
    uint64_t time, exceptions, irq, broad, gpu;
    uint64_t aborts, pages, ranges, tables, ticks, jit, calls, dec, io;
    uint64_t encode, bin, render, copy, other, triangles;
};
static inline unsigned phase26(unsigned clears){
    /* 970 full clears per demo1 run. Exclude loading and shutdown. */
    return clears%970;
}
static inline int jit26(uint64_t pc){
    return pc-0xfffffff200000000ull < (64ull<<20);
}
