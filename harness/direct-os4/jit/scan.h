/* SPDX-License-Identifier: MPL-2.0
 * D12.3. The guest owns pinned RGB565PC pages. Output is firmware memory. */
static unsigned scan_rows(struct Video *v,volatile uint8_t *base,unsigned width,unsigned height,
                          unsigned stride,unsigned bytes,unsigned y,unsigned budget){
    unsigned *r=v->reg,w=r[3]>>16,h=r[3]&65535;
    if(!base || !r[7] || v->mapped!=4096 || r[4]!=16 || !w || !h ||
       w>1920 || h>1200 || ((r[6]|r[5])&1) || !fits(r[6],r[5],w*2,h) ||
       !width || width>4096 || !height || height>2160 ||
       (bytes!=2 && bytes!=4) || stride<width*bytes || stride>32768)return 0;
    unsigned cols=w,rows=h;
    if(w>width || h>height){
        if(width*h<=height*w){cols=width;rows=h*width/w;}
        else{rows=height;cols=w*height/h;}
    }
    if(!cols || !rows)return 0;
    if(y>=rows)y=0;
    while(y<rows && budget--){
#ifdef PUMP30
        PUMP30(y);
#endif
        volatile uint8_t *d=base+((height-rows)/2+y)*stride+(width-cols)/2*bytes;
        unsigned src=r[6]+(y*h/rows)*r[5];
#ifdef D22_COMPOSE
        if(y>=sy && y<ey){
            for(unsigned x=0;x<cols;x++){
                if(x==sx){x=ex-1;continue;}
                const uint8_t *p=pixel(v,src+2*x);
                if(bytes==2){d[x*2]=p[0];d[x*2+1]=p[1];}
                else{
                    unsigned c=p[0]|(p[1]<<8);
                    d[x*4]=(c&31)<<3;d[x*4+1]=(c>>3)&252;d[x*4+2]=(c>>8)&248;d[x*4+3]=255;
                }
            }
            y++;continue;
        }
#endif
        /* Full-size RGB565PC scanout. Never cross a pinned page. */
        if(bytes==2 && cols==w && !(((uintptr_t)d|src|(2*w))&7)){
            typedef uint64_t word __attribute__((may_alias));
            unsigned left=w*2;
            while(left){
                unsigned n=4096-(src&4095);
                if(n>left)n=left;
                const word *from=(const word*)pixel(v,src);
                volatile word *to=(volatile word*)d;
#if defined(CM4_RUN) && defined(__aarch64__) && !defined(__AARCH64EB__)
                /* The five-instruction loop on the A72 display core is
                 * sensitive to alignment. n is positive and divisible by 8. */
                uintptr_t cursor=(uintptr_t)from,limit=cursor+n;
                uintptr_t delta=(uintptr_t)to-cursor;
                uint64_t value;
                __asm__ volatile(
                    ".p2align 5\n"
                    "1: ldr %1,[%0]\n\t"
                    "str %1,[%2,%0]\n\t"
                    "add %0,%0,#8\n\t"
                    "cmp %0,%3\n\t"
                    "b.ne 1b"
                    : "+&r"(cursor),"=&r"(value)
                    : "r"(delta),"r"(limit) : "cc","memory");
#else
                for(unsigned j=0;j<n/8;j++)to[j]=from[j];
#endif
                d+=n;src+=n;left-=n;
            }
            y++;
            continue;
        }
        for(unsigned x=0;x<cols;x++,d+=bytes){
            const uint8_t *p=pixel(v,src+(x*w/cols)*2);
            unsigned lo=p[0],hi=p[1];
            if(bytes==2){d[0]=lo;d[1]=hi;}
            else{
                unsigned g=(lo>>5)|((hi&7)<<3);
                d[0]=(lo<<3)|((lo&31)>>2);
                d[1]=(g<<2)|(g>>4);
                d[2]=(hi&248)|(hi>>5);
                d[3]=255;
            }
        }
        y++;
    }
    return y==rows?~0u:y;
}
