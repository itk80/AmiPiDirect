/* SPDX-License-Identifier: MPL-2.0 */
#define TEST39 1
#define D39 1
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "quad.h"
#include "bridge.c"
struct bus39 model39;
uint8_t chip39[0x200000];
unsigned __real_usbPortAccess(struct UsbPort *p,unsigned o,int n,int w,unsigned v){
    (void)p;(void)n;(void)w;(void)v;return o;
}
static struct {bool active;} ps={true};
static bool simulated;
static uint64_t freq=1000000;
static unsigned ram[0x100000],dma=0x3d0,irq,status,cmd,index39,reg[32],swapped;
static int rp_cycle(void *l,unsigned a,unsigned n,bool wr,unsigned *v){
    assert(l==&ps);
#ifdef D40
#ifdef D41
    if(a<0x200000){assert(n==2&&!(a&1));if(wr)ram[a/2]=*v;else *v=ram[a/2];return 0;}
#endif
    if(a==0xdff006){*v=cmd<<8;return 0;}
    if(ram40(a)){
        if(wr){assert(video40(a,*v));ram[a/2]=*v;}else *v=ram[a/2];
        return 0;
    }
    if(wr && video40(a,*v) && a!=0xdff096 && a!=0xdff09c)return 0;
    if(wr)assert(video40(a,*v)||allow35(a,*v)||ram39(a)||ata39write(a,*v));
#else
    if(wr)assert(allow35(a,*v)||ram39(a)||ata39write(a,*v));
#endif
    if(ram35(a)||ram39(a)){
        if(wr)ram[a/2]=*v;else *v=ram[a/2];
    }else if(a==0xdff002)*v=dma;
    else if(a==0xdff01c)*v=0;
    else if(a==0xdff01e)*v=irq;
    else if(a==0xdff096){if(*v&32768)dma|=*v&2047;else dma&=~*v;}
    else if(a==0xdff09c)irq&=~*v;
    else if(a>=0xdff0a0&&a<0xdff0e0)reg[(a-0xdff0a0)/2]=*v;
    else if(a==ATA39+28){
        if(wr){cmd=*v;index39=0;status=0x58;}else *v=status;
    }else if(a==ATA39){
        assert(!wr&&n==2&&index39<256);
        unsigned w=cmd==0xec?(index39==49?512:index39==60?800:0):0x1234;
        *v=swapped?w:((w&255)<<8)|(w>>8);
        if(++index39==256)status=0x50;
    }else if(!wr)*v=0;
    return 0;
}
#include "../d35/physical.inc"
#include "bus.inc"
static unsigned port(unsigned r,unsigned w,unsigned v){
    return __wrap_usbPortAccess(0,r,4,w,v);
}
static unsigned run(unsigned op,unsigned off,unsigned n){
    port(0xc8,1,4096);port(0xcc,1,n);port(0xd0,1,off);
    unsigned rc=port(0xc4,1,op);
    if(rc)return rc;
    model39.size=__builtin_bswap32(n);model39.offset=__builtin_bswap32(off);
    for(unsigned t=0;t<=510000&&model39.state==1;t+=100)poll39(t);
    assert(model39.state==2);
    return port(0xc4,1,COLLECT39);
}
int main(void){
    assert(port(0xa0,0,0)==0xa0&&port(0xc0,0,0)==BUS39_ID);
    assert(!ata39write(ATA39+28,0x30)&&!ata39write(ATA39,0));
    assert(!allow35(0xdff0d2,512)&&!allow35(0xdff09c,0xffff));
    for(unsigned i=0;i<1100;i++)poll35(i);
    assert(a35.verified==8192);
    poll39(0);assert(io39.owned==1&&dma==0x210);
    struct PaulaModel m={.output_mask=15,.channel={{.sample=-128,.volume=64},{.sample=127,.volume=1},{.sample=5,.volume=10},{.sample=-6,.volume=32}}};
    for(unsigned i=0;i<4800;i++)tap39(&stereo35,&m);
    for(unsigned i=0;i<300;i++)poll35(i);
    assert((dma&0x20f)==0x20f && reg[4]==64 && reg[12]==1);
    assert(ram[(CHIP35+SLOT35)/2]==0x8080 && ram[(CHIP35+SLOT35+512)/2]==0x7f7f);
    irq=0x180;poll35(320);assert(!a35.irq);
    for(unsigned i=1;i<=7;i++){irq=IRQ35;for(unsigned j=0;j<160;j++)poll35(21000*i+j);}
    assert(dma==0x210 && a35.state==2 && !a35.starved);
    for(unsigned k=0;k<4;k++)assert(voices39[k]==4);
    for(unsigned i=0;i<4096;i++)chip39[4096+i]=i;
    assert(run(SEND39,0x5f000,4096)==0);
    memset(chip39+4096,0,4096);
    assert(run(RECEIVE39,0x5f000,4096)==0);
    for(unsigned i=0;i<4096;i++)assert(chip39[4096+i]==(uint8_t)i);
    assert(run(SEND39,0x5f002,4096)==RANGE39&&run(RECEIVE39,3,2)==RANGE39);
    assert(run(IDENT39,0,512)==ABSENT39);
    status=0xff;assert(run(IDENT39,0,512)==ABSENT39);
    status=0x80;assert(run(IDENT39,0,512)==TIME39);
    for(swapped=0;swapped<2;swapped++){
        status=0x50;assert(!run(IDENT39,0,512)&&io39.capacity==800);
        assert(!run(SECTOR39,799,512)&&chip39[4096]==0x34&&chip39[4097]==0x12);
        assert(run(SECTOR39,800,512)==RANGE39);
    }
    puts("PASS D39 quad IRQ, volumes, Chip transfer, IDE absent, timeout, IDENTIFY, LBA28 both byte orders");
    return 0;
}
