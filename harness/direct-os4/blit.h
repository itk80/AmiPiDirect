/* SPDX-License-Identifier: MPL-2.0
 * Synchronous area and line blitter for the QEMU Classic display. No DMA timing. */
#pragma once
#include <stdint.h>
static inline unsigned br16(const uint8_t *b,unsigned i)
{
    return (b[i]<<8)|b[i+1];
}
static inline void bw16(uint8_t *b,unsigned i,unsigned v)
{
    b[i]=v>>8;
    b[i+1]=v;
}
static inline uint16_t logic16(unsigned op,unsigned a,unsigned b,unsigned c)
{
    unsigned v=0;
    for (unsigned i=0;i<8;i++)
        if (op&(1u<<i)) v|=(i&4?a:~a)&(i&2?b:~b)&(i&1?c:~c);
    return v;
}
static inline unsigned shift16(unsigned prev,unsigned v,unsigned shift,int dec)
{
    return (dec?((v<<16)|prev)>>(16-shift):((prev<<16)|v)>>shift)&65535;
}
/* BLTCON1 line mode. The major step always runs, the minor step
 * only when SIGN is clear. D starts independently, then follows C. */
static inline int line_blit(uint8_t *r,unsigned w,unsigned h,
                            uint16_t (*rd)(uint32_t),void (*wr)(uint32_t,uint16_t))
{
    if (w!=2 || !h || h>32768) return 0;
    unsigned ctl=br16(r,0x40), mode=br16(r,0x42);
    unsigned x=ctl>>12, phase=mode>>12, neg=mode&64, used=0, any=0;
    unsigned c=((br16(r,0x48)<<16)|br16(r,0x4a))&0x1ffffe;
    unsigned d=((br16(r,0x54)<<16)|br16(r,0x56))&0x1ffffe;
    uint16_t err=br16(r,0x52);
    int stride=(int16_t)(br16(r,0x60)&0xfffe);
    int horizontal=mode&16;
    int dx=(mode&(horizontal?4:8))?-1:1;
    int dy=(mode&(horizontal?8:4))?-stride:stride;
    for (unsigned j=0;j<h;j++) {
        unsigned a=(br16(r,0x74)&br16(r,0x44))>>x;
        unsigned b=(br16(r,0x72)>>phase)&1;
        unsigned src=ctl&0x200?rd(c):br16(r,0x70);
        unsigned out=logic16(ctl,a,b?65535:0,src);
        if (!used || !(mode&2)) {
            if (ctl&0x200) wr(d,out);
            any|=out;
        }
        used=1;
        if (ctl&0x800) err+=br16(r,neg?0x62:0x64);
        if (horizontal || !neg) {
            x=(x+dx)&15;
            if (x==(dx>0?0:15)) c+=2*dx;
        }
        if (!horizontal || !neg) { c+=dy; used=0; }
        d=c=c&0x1ffffe;
        neg=err&0x8000;
        phase=(phase+15)&15;
    }
    bw16(r,0x40,(ctl&0xfff)|(x<<12));
    bw16(r,0x42,(mode&0xfbf)|(phase<<12)|(neg?64:0));
    bw16(r,0x52,err);
    bw16(r,0x48,c>>16); bw16(r,0x4a,c);
    bw16(r,0x54,d>>16); bw16(r,0x56,d);
    bw16(r,2,any?0:0x2000);
    return 1;
}
static inline int area_blit(uint8_t *r,unsigned w,unsigned h,
                           uint16_t (*read_word)(uint32_t),void (*write_word)(uint32_t,uint16_t))
{
    unsigned ctl=br16(r,0x40), mode=br16(r,0x42);
    if (mode&1) return line_blit(r,w,h,read_word,write_word);
    if (!w || !h || w*h>1048576) return 0;
    int dec=mode&2, step=dec?-2:2;
    unsigned ptr[4],mod[4],offset[]={0x50,0x4c,0x48,0x54};
    unsigned mo[]={0x64,0x62,0x60,0x66};
    for (unsigned i=0;i<4;i++) {
        unsigned p=offset[i];
        ptr[i]=((br16(r,p)<<16)|br16(r,p+2))&0x1ffffe;
        mod[i]=(int16_t)(br16(r,mo[i])&0xfffe);
    }
    unsigned pa=0,pb=0,any=0;
    for (unsigned y=0;y<h;y++) {
        unsigned carry=mode&4;
        for (unsigned x=0;x<w;x++) {
            unsigned a=ctl&0x800?read_word(ptr[0]):br16(r,0x74);
            unsigned b=ctl&0x400?read_word(ptr[1]):br16(r,0x72);
            unsigned c=ctl&0x200?read_word(ptr[2]):br16(r,0x70);
            if (!x) a&=br16(r,0x44);
            if (x==w-1) a&=br16(r,0x46);
            unsigned d=logic16(ctl,shift16(pa,a,ctl>>12,dec),
                               shift16(pb,b,mode>>12,dec),c);
            pa=a; pb=b;
            if (mode&0x18) for (unsigned bit=1;bit<=0x8000;bit<<=1) {
                unsigned old=d&bit;
                if (carry) d=(mode&8)?d|bit:d^bit;
                if (old) carry=!carry;
            }
            any|=d;
            if (ctl&0x100) write_word(ptr[3],d);
            for (unsigned i=0;i<4;i++) if (ctl&(0x800>>i))
                ptr[i]=(ptr[i]+step)&0x1ffffe;
        }
        for (unsigned i=0;i<4;i++) if (ctl&(0x800>>i))
            ptr[i]=(ptr[i]+(dec?-mod[i]:mod[i]))&0x1ffffe;
    }
    for (unsigned i=0;i<4;i++) if (ctl&(0x800>>i)) {
        bw16(r,offset[i],ptr[i]>>16);
        bw16(r,offset[i]+2,ptr[i]);
    }
    bw16(r,2,any?0:0x2000);
    return 1;
}
