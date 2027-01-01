/* SPDX-License-Identifier: MPL-2.0 */
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "link.h"
static struct DirectNet station;
static unsigned char pages[8192];
#define AT(pa) ((pa)==LINK_PA?(void*)&station:(void*)&pages[(pa)-1])
#define say(s) ((void)0)
static unsigned video_translate(unsigned v){
    if(v<0x1000000 || v>=0x1002000)return 0;
    return ((v-0x1000000)^4096)+1;
}
static unsigned dma32(uint8_t *p){return 0;}
#include "ethernet.inc"
int main(void){
    struct RadioBox *b=&station.radio;
    station.ready=1;
    unsigned caps=ethernet(28,0,0);
    assert(caps==EXPECT);
    assert(!ethernet(24,1,1) && ethernet(24,5,1)==2);
    b->ready=1;
    assert(ethernet(28,0,0)==(EXPECT|10));
    ethernet(16,0x1000ff0,1);
    ethernet(20,0,1);
    for(unsigned i=0;i<WIFI_STATUS_SIZE;i++)b->snapshot[i]=i;
    assert(!ethernet(24,4,1));
    assert(!memcmp(pages+8176,b->snapshot,16));
    assert(!memcmp(pages,b->snapshot+16,WIFI_STATUS_SIZE-16));
    pages[8176]=3;pages[8177]=0;memcpy(pages+8178,"lab",3);
    ethernet(20,97,1);assert(ethernet(24,7,1)==1);
    ethernet(20,98,1);assert(!ethernet(24,9,1));
    assert(!memcmp(b->request,pages+8176,16) && !memcmp(b->request+16,pages,82));
    assert(ethernet(24,8,1)==2);
    b->command=0;
    ethernet(16,0x1001ff0,1);
    assert(ethernet(24,7,1)==1 && !b->command);
    assert(ethernet(24,4,1)==1);
    puts("PASS APWF guest capabilities, zero length status, split pages, invalid mapping, busy");
    return 0;
}
