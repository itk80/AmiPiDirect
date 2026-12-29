/* SPDX-License-Identifier: MPL-2.0
 * LE stage only, with the data cache disabled. Use the existing Pi 5
 * mailbox property list and validate the memory before touching it. */
#include "platform.h"
#include "ppc_screen.h"
#define IO(a) (*(volatile uint32_t *)(uintptr_t)(a))
#ifdef CORE_2712
#include "pi5_mailbox.h"
#else
static uint32_t request(struct Pi5Screen *s){
    uint32_t r[21];
    for(unsigned i=0;i<21;i++)r[i]=pi5_fb_request[i];
    r[1]=0x80000000;r[4]=r[9]=0x80000008;r[14]=r[18]=0x80000004;
    r[5]=0xf0000000;r[6]=1920*1080*4;r[10]=1920;r[11]=1080;r[15]=32;r[19]=7680;
    return pi5_fb_layout(s,r)==0x30000000?0x42000000:0;
}
#endif
int display_init(void){
    struct Pi5Screen s={0};
    uint32_t pa=request(&s);
    if(!pa)return 0;
    unsigned info[]={pa,s.width,s.height,s.pitch,s.bytes};
    for(unsigned i=0;i<5;i++)IO(DISPLAY_INFO+4*i)=__builtin_bswap32(info[i]);
    /* Colour bars before the BE translator takes over. */
    for(unsigned y=0;y<16;y++)for(unsigned x=0;x<s.width;x++){
        unsigned band=x*3/s.width;
        uintptr_t p=pa+s.pitch*y+x*s.bytes;
        if(s.bytes==4)IO(p)=0xff000000|(0xff<<(16-8*band));
        else *(volatile uint16_t*)p=band==0?0xf800:band==1?0x07e0:0x001f;
    }
    asm volatile("dsb sy":::"memory");
    return 1;
}
