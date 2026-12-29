/* SPDX-License-Identifier: MPL-2.0 */
#include "rp_regs.h"
enum { MB=0x40ff00, EVENTS=0x800c, CLEAR=0xb00c, TRIGGER=0xa008,
       ENABLE=0xa010, DMAC=0x188000, CH2=DMAC+0x200 };
static unsigned rd(struct rp_regs *r,unsigned off){return r->read(r->ctx,off);}
static void wr(struct rp_regs *r,unsigned off,unsigned val){r->write(r->ctx,off,val);}
bool rp_mailbox(struct rp_regs *r,uint8_t *p,unsigned expected){
    unsigned n=p[0]+256u*p[1];
    if(n>252 || !expected || expected>252 || !r->limit)return false;
    wr(r,ENABLE,1);
    wr(r,CLEAR,1);
    if(rd(r,EVENTS)&1)return false;
    for(unsigned i=4;i<n+4;i+=4){
        uint32_t val=0;
        for(unsigned j=0;j<4 && i+j<n+4;j++)val|=(uint32_t)p[i+j]<<(8*j);
        wr(r,MB+i,val);
    }
    wr(r,MB,n|((unsigned)p[2]<<16)|((unsigned)p[3]<<24));
    wr(r,TRIGGER,1);
    for(unsigned i=0;i<r->limit;i++){
        if(!(rd(r,EVENTS)&1))continue;
        wr(r,CLEAR,1);
        if(rd(r,MB)!=expected)return false;
        for(unsigned j=0;j<expected+4;j+=4){
            unsigned val=j?rd(r,MB+j):expected;
            for(unsigned k=0;k<4 && j+k<expected+4;k++)p[j+k]=val>>(8*k);
        }
        return true;
    }
    return false;
}
/* Caller reserves a coherent ring and exclusively owns a stopped channel. */
bool rp_dma_arm(struct rp_regs *r,unsigned pa){
    if(!pa || (pa&3) || pa>0xffffffffu-RP_WORDS*4 || (rd(r,DMAC+24)&2))return false;
    wr(r,CH2,0x40178014);wr(r,CH2+4,0xc0);
    wr(r,CH2+8,pa);wr(r,CH2+12,0x10);
    wr(r,CH2+16,RP_WORDS-1);wr(r,CH2+20,0);
    wr(r,CH2+40,0);wr(r,CH2+44,0);
    wr(r,CH2+24,0x1210);wr(r,CH2+28,0x8040);
    wr(r,CH2+32,0x3b5);wr(r,CH2+36,0x700012);
    wr(r,CH2+0x98,~0u);
    wr(r,CH2+128,0);wr(r,CH2+132,0);
    wr(r,CH2+144,0);wr(r,CH2+148,0);
    unsigned cfg=rd(r,DMAC+16);
    if(!(cfg&1))wr(r,DMAC+16,cfg|1);
    wr(r,DMAC+24,0x2000202);
    return (rd(r,DMAC+24)&2)!=0;
}
bool rp_dma_wait(struct rp_regs *r,unsigned pa,unsigned next){
    if(next>=RP_WORDS)return false;
    for(unsigned i=0;i<r->limit;i++){
        unsigned offset=rd(r,CH2+8)-pa;
        if(offset>RP_WORDS*4 || (offset&3))return false;
        if(offset==next*4 || (!next && offset==RP_WORDS*4))return true;
    }
    return false;
}
