/* SPDX-License-Identifier: MPL-2.0 */
#include "map.h"
#include <assert.h>
#include <stdio.h>
static unsigned char used[1<<19];
int main(void){
    assert(!direct_pa(0x43ffffff)&&!direct_pa(PPC_LIMIT));
    for(unsigned a=0x44000000;a<PPC_LIMIT;a+=4096){
        unsigned pa=direct_pa(a);
        assert(pa && pa<0x7c200000 && !used[pa>>12]++);
#ifdef D22
        assert(pa>=0x05400000 && pa<0x7c000000);
        assert(pa<0x54000000 || pa>=0x56c00000);
        assert(pa<0x50000000 || (pa>=0x50600000 && pa<0x50800000) || pa>=0x54000000);
#endif
        assert(direct_pa(a+4095)==pa+4095);
        assert(direct_frame(pa)==(a>=0x44800000));
    }
    for(unsigned i=0;i<sizeof used;i++)if(!used[i])assert(!direct_frame(i<<12));
    assert(!direct_frame(0x4bf00000)&&!direct_frame(0x4c000000)&&!direct_frame(0x68400000));
    assert(!direct_span(0x44000000,4096) && !direct_span(0x44800000,0xffffffff));
    assert(!direct_span(PPC_LIMIT-4096,8192) && !direct_span(PPC_LIMIT,1));
    for(unsigned a=0x44800000;a<=PPC_LIMIT-0x200000;a+=4096){
        unsigned pa=direct_span(a,0x200000);
        assert(!!pa==(direct_pa(a+0x1fffff)==direct_pa(a)+0x1fffff));
        if(pa)assert(pa==direct_pa(a));
    }
    printf("PASS %u MiB map, DMA, framebuffer bounds\n",D20);
}
