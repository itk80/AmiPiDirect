/* SPDX-License-Identifier: MPL-2.0
 * One request at a time. CPU1 BE produces, CPU0 LE consumes.
 * Byte state, BE32 address and count in sectors. Outside guest RAM. */
#pragma once
#include <stdint.h>
struct port3 {
    uint8_t state,op,reserved[2],first[4],count[4];
    uint8_t data[65536] __attribute__((aligned(64)));
};
static inline unsigned get3(const uint8_t *p){
    return ((unsigned)p[0]<<24)|(p[1]<<16)|(p[2]<<8)|p[3];
}
static inline void put3(uint8_t *p,unsigned v){
    p[0]=v>>24;p[1]=v>>16;p[2]=v>>8;p[3]=v;
}
enum { READ3=1,WRITE3,FLUSH3 };
#define PORT3 0x68a00000ul
