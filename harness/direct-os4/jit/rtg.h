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
#if (defined(CM4_RUN) || defined(CORE_2712)) && defined(D21)
#include "rtg_copy4.h"
#endif
/* Its own function: inlined into the fault handler of host.c the same fill ran at a third of the speed on CM4
   (770 against 2230 MiB/s for 2 MiB rectangles, 2026-12-30). */
static __attribute__((noinline)) int rectangle(struct Video *v,unsigned op){
    unsigned *r=v->reg,src=r[8],dst=r[9],sp=r[10],dp=r[11],w=r[12],h=r[13];
    if(v->mapped!=4096 || op<1 || op>4 || !fits(dst,dp,w,h))return 0;
    if(op==1 && !fits(src,sp,w,h))return 0;
    if(op==1 && sp!=dp && h>1){
#if (defined(CM4_RUN) || defined(CORE_2712)) && defined(D21)
        /* Both fits checks bound the products to VR_BYTES. Never reorder
         * potentially overlapping rows with different strides. */
        if(src+(h-1)*sp+w<=dst || dst+(h-1)*dp+w<=src){
            for(unsigned y=0;y<h;y++,src+=sp,dst+=dp){
                unsigned n=w;
                while(n){
                    unsigned a=src+w-n,b=dst+w-n;
                    unsigned count=room4(v,b,room4(v,a,n));
                    stream4(pixel(v,b),pixel(v,a),count,copy_mode4);
                    n-=count;
                }
            }
            return 1;
        }
#endif
        return 0;
    }
    unsigned unit=op==2?2:op==3?4:1;
    if((dst|dp|w)&(unit-1))return 0;
    int back=op==1 && dst>src;
#ifdef D21
#if defined(CM4_RUN) || defined(CORE_2712)
    /* Split at BOTH mappings. A72 allows unaligned integer accesses in
       normal RAM. Keep memmove order even with a one-byte displacement. */
    if(op==1 && w>=32){
        typedef uint64_t span64 __attribute__((may_alias,aligned(1)));
        if(src==dst)return 1;
        unsigned gap=back?dst-src:src-dst;
        /* On CM4 wide neighbouring rows within one pitch are faster
         * in the original direction. Keep this control in production. */
        if(copy_mode4>=2 && w>=256 && gap>=w
#ifndef CM4_E9_AB
           && (w<=512 || gap>=sp)
#endif
        ){
            rows4copy(v,src,dst,sp,w,h,copy_mode4);
            return 1;
        }
        for(unsigned i=0;i<h;i++){
            unsigned y=back?h-1-i:i, left=w;
            while(left){
                unsigned x=back?left-1:w-left;
                unsigned a=src+y*sp+x,b=dst+y*dp+x;
                unsigned n=back?(a&4095)+1:4096-(a&4095);
                unsigned room=back?(b&4095)+1:4096-(b&4095);
                if(n>room)n=room;
                if(n>left)n=left;
                unsigned skip=back?n-1:0;
                const uint8_t *from=pixel(v,a-skip);
                uint8_t *to=pixel(v,b-skip);
                left-=n;
                if(back){
                    /* Load all four before any store for sub-word overlap. */
                    while(n>=32){
                        n-=32;
                        const span64 *a=(const span64*)(from+n);
                        span64 *b=(span64*)(to+n);
                        span64 p=a[0],q=a[1],r=a[2],s=a[3];
                        b[3]=s;b[2]=r;b[1]=q;b[0]=p;
                    }
                    while(n>=8){ n-=8; *(span64*)(to+n)=*(const span64*)(from+n); }
                    while(n){ --n; to[n]=from[n]; }
                }else{
                    unsigned j=0;
                    for(;j+32<=n;j+=32){
                        const span64 *a=(const span64*)(from+j);
                        span64 *b=(span64*)(to+j);
                        span64 p=a[0],q=a[1],r=a[2],s=a[3];
                        b[0]=p;b[1]=q;b[2]=r;b[3]=s;
                    }
                    for(;j+8<=n;j+=8)*(span64*)(to+j)=*(const span64*)(from+j);
                    for(;j<n;j++)to[j]=from[j];
                }
            }
        }
        return 1;
    }
    /* RectFill often starts at x=1. Align each row, rotate the pattern
       to the byte phase at the first full word, then split at page ends. */
    if((op==2 || op==3) && w>=16){
        typedef uint64_t word4 __attribute__((may_alias));
        unsigned pattern=op==2?(r[14]&65535)*0x10001u:r[14];
        for(unsigned y=0;y<h;y++){
            unsigned base=dst+y*dp,x=0;
            while((base+x)&7){
                *pixel(v,base+x)=pattern>>(24-8*(x&3));x++;
            }
            unsigned shift=8*(x&3);
            unsigned bits=shift?(pattern<<shift)|(pattern>>(32-shift)):pattern;
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
            bits=__builtin_bswap32(bits);
#endif
            word4 fill=bits*0x100000001ull;
            while(w-x>=8){
                unsigned n=4096-((base+x)&4095);
                if(n>w-x)n=(w-x)&~7u;
                word4 *out=(word4*)pixel(v,base+x);
                for(unsigned j=0;j<n/8;j++)out[j]=fill;
                x+=n;
            }
            for(;x<w;x++)*pixel(v,base+x)=pattern>>(24-8*(x&3));
        }
        return 1;
    }
#endif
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
