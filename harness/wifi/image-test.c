/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "image.h"
static uint8_t d[256];
static void word(unsigned n,unsigned v){
    for(int i=3;i>=0;i--){d[n+i]=v;v>>=8;}
}
int main(void){
    const char names[]="linux,initrd-start\0linux,initrd-end";
    for(unsigned pi=0;pi<2;pi++)for(int n=4;n<=8;n+=4){
        memset(d,0,sizeof d);
        word(0,0xd00dfeed);word(4,sizeof d);word(8,56);word(12,172);
        word(32,sizeof names);memcpy(d+172,names,sizeof names);
        word(56,1);word(64,1);memcpy(d+68,"chosen",7);
        unsigned a=76,b=a+12+n,e=b+12+n;
        word(a,3);word(a+4,n);word(a+8+n,pi?0x02000000:RADIO_AT);
        word(b,3);word(b+4,n);word(b+8,19);word(b+8+n,RADIO_AT+4096);
        word(e,2);word(e+4,2);word(e+8,9);word(36,e+12-56);
        assert(radio_bytes(d,sizeof d,pi)==4096);
        assert(!radio_bytes(d,sizeof d,!pi));
        for(unsigned j=0;j<sizeof d;j++)assert(!radio_bytes(d,j,pi));
        d[68]='b';assert(!radio_bytes(d,sizeof d,pi));d[68]='c';
        word(b+8+n,RADIO_AT+0x100001);assert(!radio_bytes(d,sizeof d,pi));
        word(b+8+n,RADIO_AT);assert(!radio_bytes(d,sizeof d,pi));
        word(b+8+n,RADIO_AT+4096);word(b+4,0xffffffff);
        assert(!radio_bytes(d,sizeof d,pi));
    }
    puts("PASS 32/64-bit initrd, profiles, truncation, bounds, no radio");
    return 0;
}
