/* SPDX-License-Identifier: MPL-2.0
 * CM4 and CM5, display CPU only. Compare four independent CRC32C lanes. Stage
 * the exact data hashed so a concurrent PPC update cannot poison history. */
typedef uint64_t pixel64 __attribute__((may_alias));
struct Delta4 {
    unsigned sig[1014][4],epoch,off,valid,frame,total;
    pixel64 line[512];
};
static inline unsigned lane4(unsigned prev,uint64_t data){
    asm("crc32cx %w0,%w0,%1":"+r"(prev):"r"(data));
    return prev;
}
static int native4(struct Video *v,const unsigned *fb){
    unsigned *r=v->reg;
    return fb[0] && !(fb[0]&7) && fb[1]==1920 && fb[2]==1080 &&
        fb[3]==3840 && fb[4]==2 && r[7] && v->mapped==4096 &&
        r[3]==((1920u<<16)|1080) && r[4]==16 && r[5]==3840 &&
        !(r[6]&31) && fits(r[6],3840,3840,1080);
}
#define FRAME4 (3840u*1080)
static unsigned delta4(struct Delta4 *s,struct Video *v,volatile pixel64 *out,unsigned epoch){
    unsigned off=v->reg[6],done=0,n=0,written=0;
    int refresh=!s->valid||s->epoch!=epoch||s->off!=off;
    s->valid=1;s->epoch=epoch;s->off=off;
    while(done<FRAME4){
#ifdef PUMP30
        PUMP30(n);
#endif
        unsigned len=4096-((off+done)&4095);
        if(len>FRAME4-done)len=FRAME4-done;
        const pixel64 *src=(const pixel64*)pixel(v,off+done);
        unsigned a=0,b=0,c=0,d=0;
        for(unsigned j=0;j<len/8;j+=4){
            uint64_t x=src[j],y=src[j+1],z=src[j+2],w=src[j+3];
            a=lane4(a,x);b=lane4(b,y);c=lane4(c,z);d=lane4(d,w);
            s->line[j]=x;s->line[j+1]=y;s->line[j+2]=z;s->line[j+3]=w;
        }
        unsigned *q=s->sig[n];
        /* Bound the lifetime of a possible collision to 60 scans. */
        if(refresh || n%60==s->frame || a!=q[0]||b!=q[1]||c!=q[2]||d!=q[3]){
            for(unsigned j=0;j<len/8;j++)out[j]=s->line[j];
            q[0]=a;q[1]=b;q[2]=c;q[3]=d;
            written+=len;
        }
        done+=len;out+=len/8;n++;
    }
    s->frame=(s->frame+1)%60;
    s->total+=written;
    return written;
}
#if defined(RTG_STATS) && defined(CM4_RUN)
/* BCM2711 HVS5 readback only. Register layout: Linux vc4_regs.h.
 * Inspect the firmware's three list heads, never modify an unknown list. */
static void inspect4(struct Video *v,const unsigned *info,unsigned epoch,volatile unsigned *t){
    unsigned off=v->reg[6],start=off>>12,end=(off+FRAME4-1)>>12;
    unsigned first=v->page[start]+(off&4095),runs=1,high=0;
    for(unsigned j=start;j<=end;j++){
        if(j>start && v->page[j]!=v->page[j-1]+4096)runs++;
        if(v->page[j]>=0x40000000)high++;
    }
    t[4]=epoch;t[5]=info[0];t[6]=off;t[7]=first;t[8]=runs;t[9]=high;
    volatile unsigned *hvs=AT(0xfe400000);
    for(unsigned k=1;k<2;k++){
        unsigned head=hvs[8+k];t[10+13*k]=head;
        if(head<=4096-12)
            for(unsigned i=0;i<12;i++)t[11+13*k+i]=hvs[4096+head+i];
    }
}
#endif
