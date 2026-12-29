/* SPDX-License-Identifier: MPL-2.0 */
#include "overlay.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    static uint32_t s[1920*2];
    uint16_t out[16]={0};
    unsigned info[]={0,6,2,16,2};
    s[1921]=0xffff0000;s[1922]=0xff00ff00;
    assert(gl_scan((void*)out,info,0x40002,0x10001,0x20001,s));
    assert(!out[9] && out[10]==0xf800 && out[11]==0x7e0 && !out[12]);
    assert(!gl_scan((void*)out,info,0x40002,0x30001,0x20001,s));
    assert(!gl_scan((void*)out,info,0x40002,0,0xffffffff,s));
    s[0]=0xff0000ff;
    assert(gl_full((void*)out,info,0x10001,s));
    assert(!out[0] && out[2]==31 && out[3]==31 && !out[4]);
    assert(!gl_full((void*)out,info,0,s));
    puts("PASS D22 Mesa overlay crop and RGB565PC");
}
