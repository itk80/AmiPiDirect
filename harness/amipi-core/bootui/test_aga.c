/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#define CM4_PS32 1
#define GET(reg) 1000000
#include "../d40/video.h"
static uint16_t chip[0x100000];
static unsigned field,dma,writes;
static bool cycle4(unsigned a,bool word,bool write,unsigned *data){
    assert(word);
    if(ram40(a)){
        if(write){chip[a/2]=*data;writes++;}
        else *data=chip[a/2];
        return true;
    }
    if(write){
        assert(video40(a,*data));
        if(a==0xdff096)dma=*data;
    }else if(a==0xdff01e)*data=16;
    else if(a==0xdff006)*data=(field++?232:190)<<8;
    else if(a==0xdff002)*data=dma;
    else return false;
    return true;
}
#include "../d40/splash.inc"
int main(void){
    for(unsigned t=0;t<25000;t++)paint40(t);
    assert(splash40.live && !splash40.err && splash40.verified==96080);
    assert(writes==48040 && field==2 && dma==0x8380);
    for(unsigned i=0;i<48000;i++)assert(chip[PIX40/2+i]==aga_word(i));
    puts("PASS CM4 AGA, two fields, protected cycles and readback");
}
