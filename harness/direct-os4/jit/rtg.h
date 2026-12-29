/* SPDX-License-Identifier: MPL-2.0
 * D11. ARM BE register snapshot followed by pinned guest physical pages. */
#include <stdint.h>
#define VR_BYTES (16u<<20)
struct Video {
    uint32_t reg[16], mapped, draws, rejected, misses, page[4096];
};
#ifdef DIRECT_GPU_PAGES
/* Only the PPC core updates mappings and submits. Keep this table private
 * to it, outside the BE Video snapshot shared with the display core. */
static uint8_t *gpu_pages[4096];
#endif
static int fits(uint32_t off,uint32_t pitch,uint32_t width,uint32_t rows){
    return width && rows && pitch>=width &&
        off+(uint64_t)(rows-1)*pitch+width<=VR_BYTES;
}
static uint8_t *pixel(struct Video *v,unsigned a){
    return (uint8_t*)AT(v->page[a>>12])+(a&4095);
}
static int rectangle(struct Video *v,unsigned op){
    unsigned *r=v->reg,src=r[8],dst=r[9],sp=r[10],dp=r[11],w=r[12],h=r[13];
    if(v->mapped!=4096 || op<1 || op>4 || !fits(dst,dp,w,h))return 0;
    if(op==1 && (!fits(src,sp,w,h) || (sp!=dp && h>1)))return 0;
    unsigned unit=op==2?2:op==3?4:1;
    if((dst|dp|w)&(unit-1))return 0;
    int back=op==1 && dst>src;
#ifdef D21
    /* All page boundaries are naturally aligned. Walk backwards on
       overlapping copies and retain the byte path for arbitrary strides. */
    if(!((dst|dp|w|(op==1?(src|sp):0))&7)){
        typedef uint64_t word __attribute__((may_alias));
        uint32_t pattern=op==2?(r[14]&65535)*0x10001u:r[14];
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        pattern=__builtin_bswap32(pattern);
#endif
        uint64_t fill=pattern*0x100000001ull;
        for(unsigned i=0;i<h;i++){
            unsigned y=back?h-1-i:i;
            for(unsigned j=0;j<w;j+=8){
                unsigned x=back?w-8-j:j;
                word *p=(word*)pixel(v,dst+y*dp+x);
                if(op==1)*p=*(word*)pixel(v,src+y*sp+x);
                else *p=op==4?~*p:fill;
            }
        }
        return 1;
    }
#endif
    for(unsigned i=0;i<h;i++){
        unsigned y=back?h-1-i:i;
        for(unsigned j=0;j<w;j++){
            unsigned x=back?w-1-j:j;
            uint8_t *p=pixel(v,dst+y*dp+x);
            if(op==1)*p=*pixel(v,src+y*sp+x);
            else if(op==4)*p=~*p;
            else *p=r[14]>>(8*(unit-1-x%unit));
        }
    }
    return 1;
}
static unsigned video_io(struct Video *v,unsigned off,unsigned val,int wr){
    if(off>=64 || off&3)return 0;
    unsigned k=off/4,*r=v->reg;
    if(!wr)return k?r[k]:0x41505247;
    if(k==2){
        unsigned i=r[1],pa=0;
        if(i<4096){
            if(val && !(val&4095))pa=video_translate(val);
            if(v->page[i])v->mapped--;
            v->page[i]=pa;
#ifdef DIRECT_GPU_PAGES
            gpu_pages[i]=pa?(uint8_t*)AT(pa):0;
#endif
            if(pa)v->mapped++;
        }
        if(!pa)v->misses++;
        val=pa!=0;
        r[7]=0;
    }else if(k==15){
        val=rectangle(v,val);
        if(val)v->draws++;else v->rejected++;
    }else if(k==7){
        unsigned w=r[3]>>16,h=r[3]&65535;
        val=val && v->mapped==4096 && w<=1920 && h<=1200 &&
            (r[4]==16 || r[4]==32) && fits(r[6],r[5],w*(r[4]/8),h);
    }else if(k>=3 && k<=6)r[7]=0;
    r[k]=val;
    return 0;
}
