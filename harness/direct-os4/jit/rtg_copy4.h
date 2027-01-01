/* SPDX-License-Identifier: MPL-2.0
 * E9. CM4 private VRAM. Rows are ordered like memmove. Within a row
 * only the disjoint case may change direction. */
#ifndef CM4_COPY_MODE
#define CM4_COPY_MODE 3
#endif
#ifdef CM4_E9_AB
static unsigned copy_mode4=1;
#else
#define copy_mode4 CM4_COPY_MODE
#endif
typedef uint64_t word9 __attribute__((may_alias,aligned(1)));
static inline void stream4(uint8_t *d,const uint8_t *s,unsigned n,unsigned mode){
    if(mode>=3 && n>=128){
        if(mode==4){
            unsigned head=(-(uintptr_t)d)&15u;
            n-=head;
            while(head--)*d++=*s++;
        }
        while(n>=64){
#if defined(__aarch64__)
            uint64_t a,b,c,e;
            __asm__ volatile(
                "ldp %0,%1,[%4]\n\tldp %2,%3,[%4,#16]\n\t"
                "stp %0,%1,[%5]\n\tstp %2,%3,[%5,#16]\n\t"
                "ldp %0,%1,[%4,#32]\n\tldp %2,%3,[%4,#48]\n\t"
                "stp %0,%1,[%5,#32]\n\tstp %2,%3,[%5,#48]"
                : "=&r"(a),"=&r"(b),"=&r"(c),"=&r"(e): "r"(s),"r"(d):"memory");
#else
            for(unsigned i=0;i<64;i++)d[i]=s[i];
#endif
            s+=64;d+=64;n-=64;
        }
    }
    while(n>=32){
        const word9 *a=(const word9*)s;
        word9 *b=(word9*)d;
        word9 p=a[0],q=a[1],r=a[2],t=a[3];
        b[0]=p;b[1]=q;b[2]=r;b[3]=t;
        n-=32;s+=32;d+=32;
    }
    while(n>=8){*(word9*)d=*(const word9*)s;n-=8;s+=8;d+=8;}
    while(n--)*d++=*s++;
}
/* A short row can cross at most one boundary on each side. Never
 * assume adjacent guest pages are consecutive in physical memory. */
static inline unsigned room4(struct Video *v,unsigned a,unsigned left){
    unsigned n=4096-(a&4095),i=a>>12;
    if(n>=left)return left;
    if(v->page[i+1]==v->page[i]+4096u)n+=4096;
    return n<left?n:left;
}
/* Keep the A72 copy loop at the same cache-line offset as E9, even
 * when unrelated operations move in the BE worker. */
static __attribute__((noinline,aligned(64))) void rows4copy(struct Video *v,unsigned src,unsigned dst,
                                               unsigned pitch,unsigned w,unsigned h,unsigned mode){
    int back=dst>src;
    for(unsigned i=0;i<h;i++){
        unsigned y=back?h-1-i:i;
        unsigned a=src+y*pitch,b=dst+y*pitch,left=w;
        /* Hide the stride miss on short rows. Translate every hint
         * independently, including across non-contiguous pages. */
#if defined(__aarch64__)
        if(mode==3 && w<=512 && h-i>2){
            unsigned next=back?a-2*pitch:a+2*pitch;
            for(unsigned x=0;x<w;x+=64)
                __builtin_prefetch(pixel(v,next+x),0,1);
        }
#endif
        while(left){
            unsigned n=room4(v,a,left);
            n=room4(v,b,n);
            stream4(pixel(v,b),pixel(v,a),n,mode);
            left-=n;a+=n;b+=n;
        }
    }
}
