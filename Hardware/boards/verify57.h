/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
/* Compare peripheral little-endian words even on a big-endian ARM worker. */
static inline unsigned diff57(const uint8_t *p, uint32_t v){
    return v ^ ((uint32_t)p[0] | (uint32_t)p[1]<<8 |
                (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24);
}
