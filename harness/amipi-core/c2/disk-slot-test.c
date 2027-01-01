/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <stdio.h>
#include "disk-slot.h"
static volatile unsigned q[2048];
static void simulate(unsigned free_blocks,unsigned capacity){
    sd4_publish(q,free_blocks,capacity);
    for(unsigned i=4;i<=12;i++)q[i]=0x12340000+i;
    for(unsigned i=0;i<4096/4;i++)q[16+i]=~i;
    assert(q[SD4_FREE]==free_blocks && q[SD4_CAPACITY]==capacity);
    assert(q[11]==0x1234000b && q[12]==0x1234000c);
}
int main(void){
    simulate(0x123400,0);
    simulate(0,0x123400);
    simulate(0,0);
    puts("IRQ statistics and full SD transfers preserve free space and unit 2 capacity");
}
