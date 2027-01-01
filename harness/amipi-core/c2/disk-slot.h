/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
/* Shared EMMC2 queue at 0x68230000. Words 4..12 are live IRQ counters.
 * Leave header, stats and the eight-sector bounce buffer at their old ABI. */
enum { SD4_DATA=16, SD4_BLOCKS=8, SD4_FREE=SD4_DATA+SD4_BLOCKS*512/4,
       SD4_CAPACITY=SD4_FREE+1 };
enum { NV4_CAP=SD4_CAPACITY+1, NV4_INFO=NV4_CAP+1, NV4_READ=10, FAT4_READ=11, FAT4_WRITE=12 };
_Static_assert((NV4_INFO+4)*4 < 0x2000, "avoid V3D trace page");
static inline void sd4_publish(volatile unsigned *q,unsigned sectors,unsigned capacity){
    q[SD4_FREE]=sectors;
    q[SD4_CAPACITY]=capacity;
}
