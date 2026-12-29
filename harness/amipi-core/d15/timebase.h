/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
static inline uint64_t elapsed_ns(uint64_t ticks,uint64_t hz){
    return ticks/hz*1000000000ull + ticks%hz*1000000000ull/hz;
}
