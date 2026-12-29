/* SPDX-License-Identifier: MPL-2.0
 * D36-D38, private PAL A1200 profile. Register setup and field markers
 * adapted from this project's Morph 0c6cbd49 morph-{aga,live,chipdma}.h.
 * No guest-provided DMA addresses. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
enum { BASE38=0x180000, PAGE38=65536, SRC38=0x1a0000, PIX38=1024,
       WORDS38=32000, LIST38=38, SIZE38=(800<<6)|40 };
_Static_assert(PIX38+2*WORDS38<=PAGE38 && SRC38+PAGE38<=0x1e0000,"DMA limit");
struct image38 {unsigned ready; uint16_t data[WORDS38];};
extern struct image38 screen38;
static inline unsigned color38(unsigned i,unsigned low){
    unsigned r=(i>>5)*255/7,g=(i>>2&7)*255/7,b=(i&3)*85;
    unsigned s=low?0:4;
    return ((r>>s&15)<<8)|((g>>s&15)<<4)|(b>>s&15);
}
/* Sample the already composited HDMI surface. Caller services PCM between rows. */
static inline void row38(uint16_t *dst,unsigned y,const volatile uint8_t *row,unsigned w,unsigned bytes){
    for(unsigned group=0;group<20;group++){
        unsigned bits[8]={0};
        for(unsigned j=0;j<16;j++){
            unsigned x=((group*16+j)*2+1)*w/640;
            const volatile uint8_t *p=row+x*bytes;
            unsigned idx;
            if(bytes==2){
                unsigned v=p[0]|(p[1]<<8);
                idx=((v>>8)&224)|((v>>6)&28)|((v>>3)&3);
            }else idx=(p[2]&224)|((p[1]>>3)&28)|(p[0]>>6);
            for(unsigned k=0;k<8;k++)bits[k]=bits[k]*2+((idx>>k)&1);
        }
        for(unsigned k=0;k<8;k++)dst[k*4000+y*20+group]=bits[k];
    }
}
static inline unsigned list38(unsigned bank,unsigned i){
    if(i<32){
        unsigned n=i/4;
        unsigned p=BASE38+bank*PAGE38+PIX38+n*8000;
        if(!(i&1))return 0xe0+n*4+(i&2);
        return (i&2)?(p&65535):p>>16;
    }
    const unsigned tail[]={bank?0xe801:0xbe01,0xfffe,0x9c,0x8010,0xffff,0xfffe};
    return tail[i-32];
}
static inline bool ram38(unsigned a){
    unsigned o=a&65535;
    return !(a&1) && a>=BASE38 && a<SRC38+PAGE38 &&
        ((a<SRC38 && o<LIST38*2) || (o>=PIX38 && o<PIX38+WORDS38*2));
}
static inline bool allow38(unsigned a,unsigned v){
    if((a&1)||v>65535)return false;
    if(ram38(a))return (a&65535)>=PIX38 ? a>=SRC38 :
        v==list38((a-BASE38)/PAGE38,(a&65535)/2);
    if(a<0xdff000||a>0xdff1fe)return false;
    if(a>=0xdff180 && a<=0xdff1be)return v<=4095;
    switch(a&511){
    case 0x40:return v==0x9f0;
    case 0x44:case 0x46:return v==65535;
    case 0x50:return v==SRC38>>16;
    case 0x52:case 0x56:return v==PIX38;
    case 0x54:case 0x80:return v==24||v==25;
    case 0x58:return v==SIZE38;
    case 0x42:case 0x64:case 0x66:case 0x82:case 0x88:
    case 0x102:case 0x108:case 0x10a:return !v;
    case 0x8e:return v==0x2c81;
    case 0x90:return v==0xf4c1;
    case 0x92:return v==0x38;
    case 0x94:return v==0xc8;
    case 0x96:return v==0x8240||v==0x8380||v==0x1c0||v==0x1e0;
    case 0x9a:return v==0x50;
    case 0x9c:return v==0x40||v==16;
    case 0x100:return v==0x201||v==0x211;
    case 0x104:return v==0x24||v==0x124;
    case 0x106:return v==0xc00||(v&0x1dff)==0xc40;
    case 0x1fc:return v==1;
    default:return false;
    }
}
