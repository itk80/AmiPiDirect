/* SPDX-License-Identifier: MPL-2.0 */
#include <stdbool.h>
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#define CM4_PS32
#define GET(x) 1000000
#include "../d40/video.h"
static unsigned pra=0xff,ddr=2,writes,line,chip[0x10000];
static bool cia4(unsigned reg,bool wr,unsigned *v){
    assert(reg==0 || reg==2);
    unsigned *p=reg?&ddr:&pra;
    if(wr){*p=*v;writes++;}else *v=*p;
    return true;
}
static bool cycle4(unsigned a,bool word,bool wr,unsigned *v){
    assert(word);
    if(ram40(a)){
        unsigned *p=&chip[(a-LIST40)/2];
        if(wr)*p=*v;else *v=(pra&1)?0xffff:*p;
    }else if(!wr)*v=a==0xdff01e?16:a==0xdff006?(line++?232:190)<<8:0x380;
    return true;
}
#include "../d40/splash.inc"
#include "aga.inc"
int main(void){
    for(unsigned t=0;t<25000;t++)step_aga4(t);
    assert(writes==2 && pra==254 && ddr==3);
    assert(aga4_probe==0xffff00e0 && aga4_pins==0xff02fe03);
    assert(splash40.verified==96080 && !splash40.err && splash40.live && aga4_dma==0x380);
    assert(chip_select4() && writes==2);
    puts("CM4 overlay, readback, both fields and DMA OK");
}
