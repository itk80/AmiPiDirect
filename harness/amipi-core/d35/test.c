/* SPDX-License-Identifier: MPL-2.0 */
#include "stereo.h"
#include <assert.h>
#include <stdio.h>
static struct link35 {bool active;} ps={true};
static bool simulated;
static uint64_t freq=1000000;
static unsigned ram[2048],dma,irq,bad;
static int rp_cycle(struct link35 *l,unsigned a,unsigned n,bool wr,unsigned *v){
    assert(l==&ps && n==2);
    if(wr)assert(allow35(a,*v));
    if(ram35(a)){
        unsigned *w=ram+(a-CHIP35)/2;
        if(wr)*w=*v;else *v=*w^bad;
    }else if(a==0xdff002)*v=dma;
    else if(a==0xdff01c)*v=0;
    else if(a==0xdff01e)*v=irq;
    else if(a==0xdff096)dma=*v&32768?*v&32767:0;
    else if(a==0xdff09c)irq=0;
    else assert(wr);
    return 0;
}
#include "physical.inc"
int main(void){
    assert(!allow35(CHIP35-2,0)&&!allow35(CHIP35+4096,0)&&!allow35(CHIP35+1,0));
    assert(!allow35(0xdff096,0xffff)&&!allow35(0xdff0b2,0)&&!allow35(0xdff0a8,33));
    bad=1;
    for(unsigned i=0;i<600;i++)poll35(i);
    assert(a35.err==4&&!dma);
    bad=0;a35=(__typeof__(a35)){0};
    for(unsigned i=0;i<600;i++)poll35(i);
    assert(a35.verified==4096);
    for(unsigned i=0;i<12000;i++)tap35(&stereo35,(int16_t[]){0,0});
    assert(!stereo35.in&&!stereo35.drop);
    stereo35=(struct stream35){0};
    for(unsigned i=0;i<4800;i++)tap35(&stereo35,(int16_t[]){32767,-32768});
    for(unsigned i=0;i<150;i++)poll35(i);
    assert(dma==515 && ram[512]==0x7f7f && ram[768]==0x8080);
    for(unsigned j=1;j<=7;j++){
        irq=0x180;
        for(unsigned i=0;i<90;i++)poll35(21000*j+i);
        assert(!a35.fill || (a35.fill!=a35.play && a35.fill!=a35.queued));
    }
    assert(!a35.starved && !dma && a35.state==2 && a35.left==4 && a35.right==4);
    for(unsigned i=0;i<11000;i++)tap35(&stereo35,(int16_t[]){2000,0});
    assert(stereo35.drop);
    for(unsigned i=0;i<150;i++)poll35(200000+i);
    poll35(260000);
    assert(a35.err==8&&!dma);
    puts("PASS D35 range, readback, stereo, DMA, silence, overflow, timeout");
}
