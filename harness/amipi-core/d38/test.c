/* SPDX-License-Identifier: MPL-2.0 */
#include "video.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static struct {unsigned state,master;} a35={2,0};
static struct {bool active;} ps={true};
static bool simulated;
static uint64_t freq=1000000;
static unsigned ram[3*32768],regs[256],colors[512],dma=0x3d0,flags,line,intena=0x70;
static bool stuck;
static int rp_cycle(void *link,unsigned a,unsigned n,bool write,unsigned *v){
    assert(link==&ps && n==2);
    if(write)assert(allow38(a,*v));
    if(ram38(a)){
        unsigned *p=ram+(a-BASE38)/2;
        if(write)*p=*v;else *v=*p;
        return 0;
    }
    unsigned r=a&511;
    if(r>=0x180){
        unsigned c=regs[0x106/2];
        unsigned *p=colors+((c>>13)*32)+((c>>9&1)*256)+(r-0x180)/2;
        if(write)*p=*v;else *v=*p;
    }else if(!write){
        *v=r==2?dma:r==0x1c?intena:r==0x1e?flags:r==6?line<<8:0;
    }else{
        regs[r/2]=*v;
        if(r==0x96){if(*v&32768)dma|=*v&2047;else dma&=~*v;}
        if(r==0x9a)intena&=~*v;
        if(r==0x9c)flags&=~*v;
        if(r==0x58){
            assert((dma&0x240)==0x240 && regs[0x40/2]==0x9f0);
            unsigned dst=regs[0x54/2]-24;
            assert(dst<=1 && (!(dma&0x180)||dst+24!=regs[0x80/2]));
            memcpy(ram+dst*32768+512,ram+65536+512,WORDS38*sizeof(unsigned));
            if(!stuck)flags|=64;
        }
    }
    return 0;
}
static bool rd35(unsigned a,unsigned *v){return !rp_cycle(&ps,a,2,false,v);}
#include "physical.inc"
static void run38(unsigned limit){
    for(unsigned i=0;i<limit && !ag38.error;i++){
        static uint64_t t;t+=40;
        if(ag38.live && !(i%500)){
            unsigned bank=regs[0x80/2]-24;
            assert(bank<2);
            for(unsigned k=0;k<LIST38;k++)assert(ram[bank*32768+k]==list38(bank,k));
            line=ram[bank*32768+32]>>8;flags|=16;
        }
        poll38(t);
    }
}
int main(void){
    assert(!ram38(BASE38-2)&&!ram38(SRC38+PIX38+64000)&&!ram38(0x1e0000));
    assert(!allow38(BASE38,0xffff)&&!allow38(0xdff096,0xffff)&&!allow38(0xdff054,26));
    assert(!allow38(0xdff058,0)&&!allow38(0xdff0a0,1)&&!allow38(SRC38+PIX38+1,0));
    uint8_t row[640]={0,248,224,7,31,0,255,255};
    row38(screen38.data,0,row,320,2);
    assert(screen38.data[0]==0x3000&&screen38.data[8000]==0x5000&&screen38.data[28000]==0x9000);
    screen38.ready=1;run38(30000);
    assert(!ag38.error&&ag38.checked==192000&&ag38.colors==512&&ag38.flips==1&&ag38.blits==3);
    assert((dma&0x210)==0x210 && intena==0x20 && ag38.prior==0x3d0);
    assert(ag38.active==1 && ram[32768+512]==0x3000 && a35.master==512);
    screen38.data[0]=0xffff;screen38.ready=1;run38(5000);
    assert(ag38.active==0&&ag38.flips==2&&ram[512]==65535);
    screen38.ready=1;run38(5000);assert(ag38.blits==4);
    stuck=true;screen38.data[0]=5;screen38.ready=1;run38(5000);
    assert(ag38.error==6&&!(dma&0x1c0));
    puts("PASS D36 ranges, D37 copy/timeout, D38 planar, palette, Copper, swaps and idle");
}
