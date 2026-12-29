/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
/* PAL 640x400. Copper reloads pointers at each field, never writes RAM. */
enum { LIST40=0x1e8000, PIX40=LIST40+1024, END40=PIX40+96000 };
_Static_assert(END40<=0x200000 && LIST40>0x1e1fff,"audio separation");
static inline unsigned list40(unsigned i){
    unsigned field=i/20;i%=20;
    if(i<12){
        unsigned n=i/4,p=PIX40+32000*n+field*80;
        return !(i&1)?0xe0+n*4+(i&2):(i&2)?(p&65535):p>>16;
    }
    const unsigned tail[]={0x82,field?0x8000:0x8028,field?0xe801:0xbe01,0xfffe,0x9c,0x8010,0xffff,0xfffe};
    return tail[i-12];
}
static inline bool ram40(unsigned a){
    return !(a&1)&&((a>=LIST40&&a<LIST40+80)||(a>=PIX40&&a<END40));
}
static inline bool video40(unsigned a,unsigned v){
    if(a&1||v>65535)return false;
    if(ram40(a))return a>=PIX40||v==list40((a-LIST40)/2);
    if(a<0xdff000||a>0xdff1fe)return false;
    if(a>=0xdff180&&a<=0xdff19e)return v<=4095;
    switch(a&511){
    case 0x80:return v==30;
    case 0x82:return v==0x8000;
    case 0x88:case 0x102:return !v;
    case 0x108:case 0x10a:return v==80;
    case 0x8e:return v==0x2c81;
    case 0x90:return v==0xf4c1;
    case 0x92:return v==0x3c;
    case 0x94:return v==0xd4;
    case 0x96:return v==0x8380||v==0x180;
    case 0x9a:case 0x9c:return v==16;
    case 0x100:return v==0x201||v==0xb205;
    case 0x104:return v==0x24;
    case 0x106:return v==0xc00||v==0xe00;
    case 0x1fc:return !v;
    default:return false;
    }
}
