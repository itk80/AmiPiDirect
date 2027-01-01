/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "../d20/map.h"
#define DIRECT_CORE 1
#define CM4_RUN 1
#ifndef D17
#define D17 1
#endif
#include "../../direct-os4/cow.h"
static uint16_t index4[0x800000];
static uint8_t bytes[COW_LIMIT*512];
int main(void){
    (void)queue_op;(void)rx;
    /* COW, CPU1/CPU2 state, SD channel and scanout must not be guest pages. */
    for(unsigned a=0x44000000;a<PPC_LIMIT;a+=4096){
        unsigned p=direct_pa(a);
        assert(p && (p<0x50800000||p>=0x52800000));
        assert(p<0x68000000||p>=0x69000000);
        assert(p<0x3c000000||p>=0x40000000);
    }
    cow_index=index4;cow_data=bytes;
    uint8_t page[4096]={1},got[4096]={0};
    assert(!cow_put(0x800000-8,8,page));
    cow_get(0x800000-8,8,got);
    assert(cow_hits==8 && cow_used==8 && !memcmp(got,page,4096));
    page[0]=42;
    assert(!cow_put(0x800000-8,1,page) && cow_used==8);
    /* Exercise a tag collision and an address above the old flat index. */
    unsigned high=0x800000-8+512*65536;
    page[0]=77;
    assert(!cow_put(high,1,page) && cow_used==9);
    cow_get(high,1,got);
    assert(got[0]==77);
    cow_used=COW_LIMIT;
    assert(cow_put(0,8,page)==3 && !index4[cow_slot(0,0)]);
    cow_get(0x800000-8,1,got);
    assert(got[0]==42);
}
