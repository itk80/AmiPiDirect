/* SPDX-License-Identifier: MPL-2.0
 * CM4 lab only. Writes exclusively to private TLSF scratch. */
static unsigned hist78[32];
static unsigned char *buf78;
static void record78(struct Video *v,unsigned op,unsigned ok){
    if(!ok||op<1||op>4){hist78[0]++;return;}
    unsigned *r=v->reg,w=r[12],h=r[13],s=r[8],d=r[9];
    unsigned gap=s>d?s-d:d-s;
    unsigned kind=op==1?(gap>=(h-1)*r[10]+w?1:2):op+1;
    unsigned b=w*h<=8192?0:w*h<=131072?1:w*h<=524288?2:3;
    hist78[kind*4+b]++;
    if(op==1){hist78[1]+=w*h>>10;if(gap>=w)hist78[2]+=w*h>>10;}
}
typedef uint64_t U78 __attribute__((may_alias,aligned(1)));
static inline void span78(unsigned char *dst,const unsigned char *src,unsigned n){
    for(;n>=32;n-=32,dst+=32,src+=32){
        const U78 *a=(const U78*)src;
        U78 *b=(U78*)dst,p=a[0],q=a[1],r=a[2],s=a[3];
        b[0]=p;b[1]=q;b[2]=r;b[3]=s;
    }
    while(n--)*dst++=*src++;
}
static unsigned run78(struct Video *v,unsigned cmd){
    if(cmd<32)return hist78[cmd];
    if(cmd>=32&&cmd<43)return comp4stats[cmd-32];
    if(cmd==50){for(unsigned i=0;i<32;i++)hist78[i]=0;return 0;}
    if(cmd==51)return 0x7842;
    if(cmd==52){
        if(!buf78)buf78=tlsf_malloc_aligned(tlsf,8u<<20,4096);
        if(!buf78)return 0;
        for(unsigned i=0;i<(8u<<20);i++)buf78[i]=(unsigned char)(i*13+(i>>12));
        return 1;
    }
    if(cmd==53){if(buf78)tlsf_free(tlsf,buf78);buf78=0;return 0;}
    if(!buf78 || cmd<256 || cmd>=512)return 0;
    unsigned mode=cmd&3,shape=cmd>>2&3,off=(cmd>>4&3)*32;
    unsigned w=shape==0?4096:shape==1?65536:shape==2?2097152:2048;
    unsigned rows=shape==3?1024:1,pitch=shape==3?3840:w;
    unsigned base=v->reg[6],reps=2097152/(w*rows);
    if(mode==2 && (v->mapped!=4096 || !v->reg[7] || !fits(base,pitch,w,rows)))return 0;
    unsigned char *out=buf78+(4u<<20)+off;
    unsigned t=TICK78();
    for(unsigned j=0;j<reps;j++){
        for(unsigned y=0;y<rows;y++){
            unsigned i=y*pitch;
            if(!mode){span78(out+i,buf78+i,w);continue;}
            for(unsigned x=0;x<w;){
                unsigned a=i+x,b=a+off,s=mode==2?base+a:a;
                unsigned n=4096-(s&4095),m=4096-(b&4095);
                if(n>m)n=m;
                if(n>w-x)n=w-x;
                const unsigned char *src=mode==2?pixel(v,s):buf78+(mode==3?(s^4096):s);
                span78(out+a,src,n);
                x+=n;
            }
        }
        __asm__ volatile("":::"memory");
    }
    unsigned dt=TICK78()-t;
    if(mode!=2){
        for(unsigned y=0;y<rows;y++){
            unsigned i=y*pitch;
            for(unsigned x=0;x<w;x+=257)
                if(out[i+x]!=buf78[(i+x)^(mode==3?4096:0)])return 0;
        }
    }
    return dt;
}
