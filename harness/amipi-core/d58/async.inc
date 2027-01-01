/* SPDX-License-Identifier: MPL-2.0
 * APSD v1. One outstanding request. Only CPU1 touches guest mappings.
 * CPU3 can claim QUEUED between Mesa invocations. CPU1 can take over
 * unclaimed work, never RUNNING work, even after a timeout. */
enum { IDLE58=0, QUEUED58=2, RUNNING58, DONE58, COLLECTED58 };
static struct {
    unsigned state,worker,op,first,n,id,result,issued;
    unsigned remote,local,served,alerts;
    uint8_t bytes[DIRECT_MAX*512] __attribute__((aligned(64)));
} q58;
static unsigned id58,irq58,sgi58,target58;
#define SD_SGI58 9u
static inline unsigned route58(unsigned mask){
    return mask && mask<=255 && !(mask&(mask-1)) ? (mask<<16)|SD_SGI58 : 0;
}
static unsigned state58(void){return __atomic_load_n(&q58.state,__ATOMIC_ACQUIRE);}
static void publish58(unsigned v){__atomic_store_n(&q58.state,v,__ATOMIC_RELEASE);}
extern int direct_emmc_write(unsigned,unsigned,uint8_t *);
static void service58(int remote){
    unsigned queued=QUEUED58;
    if(state58()!=queued || !__atomic_compare_exchange_n(&q58.state,&queued,RUNNING58,
            0,__ATOMIC_ACQ_REL,__ATOMIC_RELAXED))return;
    unsigned start=d56_now();
    int ok=q58.op==0x102 ? direct_emmc_write(q58.first,q58.n,q58.bytes)
                         : direct_emmc_read(q58.first,q58.n,q58.bytes);
    q58.result=ok?0:3;
    __atomic_fetch_add(remote?&q58.remote:&q58.local,1,__ATOMIC_RELAXED);
    __atomic_fetch_add(&q58.served,d56_now()-start,__ATOMIC_RELAXED);
    publish58(DONE58);
    /* The receiver checks the retained state. Late SGIs are harmless. */
    if(remote && target58){
        __asm__ volatile("dsb ishst":::"memory");
        SEND58(target58);
    }
}
static int wake58(void){
    if(irq58==1 && state58()==DONE58){
        irq58=3;q58.alerts++;
        return 1;
    }
    return 0;
}
static unsigned submit58(unsigned op){
    unsigned state=state58();
    if(op==0x103){
        if(state!=DONE58 || q58.op!=0x101 || q58.result || id58!=q58.id ||
           count!=q58.n || lba!=q58.first)return 3;
        unsigned r=submit(4);
        if(!r){reads++;publish58(COLLECTED58);}
        return r;
    }
    if(state!=IDLE58)return 9;
#ifdef DM_ASYNC
    unsigned limit=DRIVE_LIMIT;
#else
    unsigned limit=sectors;
#endif
    if(!id58 || id58>0x7fffffff)return 2;
#ifdef FAT_UNIT
    int fat=!dm_disk && (lba&FAT_TAG);
    if(fat){
        if(!fat_bounds(lba^FAT_TAG,count) || count>DIRECT_MAX)return 2;
    }else
#endif
    if(!in_drive(limit,lba,count))return 2;
#ifndef DM_ASYNC
    if(op==0x102 && lba<4096)return 2;
#endif
    if(op==0x102){
        unsigned r=submit(3);
        if(r)return r;
    }
    q58.op=op;q58.first=lba;q58.n=count;q58.id=id58;
    q58.issued=d56_now();
#ifdef FAT_UNIT
    if(fat){
        if(!fat_rw(lba,count,q58.bytes,op==0x102))return 3;
        q58.result=0;publish58(DONE58);return 8;
    }
#endif
#ifdef DM_ASYNC
    if(dm_disk || (op==0x102 && lba<4096)){
        if(!dm_async_local(lba,count,q58.bytes,op==0x102))return 2;
        q58.result=0;
        publish58(DONE58);
        return 8;
    }
#endif
    publish58(QUEUED58);
    /* OS4 probes CAPS once, before CPU3 reaches gl_loop. Service early
       requests locally, preserving exactly the same retained protocol. */
    if(!__atomic_load_n(&q58.worker,__ATOMIC_ACQUIRE))service58(0);
    __asm__ volatile("dsb ishst; sev":::"memory");
    return 8;
}
static unsigned port58(unsigned off,unsigned v,int wr){
    unsigned s=state58();
    switch(off){
    case 36:return 0x53440103;
    case 40:if(wr && s==IDLE58)id58=v;return id58;
    case 68:
        /* Bound a short-read poll to 150 us before arming PORTS. */
        while((s==QUEUED58 || s==RUNNING58) && d56_now()-q58.issued<8100)
            s=state58();
        /* fall through */
    case 44:
        /* 54 MHz CM5. Don't wait for a busy Mesa server to exit. */
        if(s==QUEUED58 && d56_now()-q58.issued>=5400)service58(0);
        return state58();
    case 48:return s>=DONE58?q58.id:0;
    case 52:return s>=DONE58?q58.result:9;
    case 56:if(wr)irq58=v&1;return irq58;
    case 60:
        if(wr && (v&0x7fffffff)==q58.id && (s==COLLECTED58 ||
           (s==DONE58 && (q58.op==0x102 || q58.result || (v>>31))))){
            if(q58.op==0x102 && !q58.result)writes++;
            irq58=0;id58=0;publish58(IDLE58);
        }
        return 0;
    case 64:return 1;
    case 0xa0:return __atomic_load_n(&q58.remote,__ATOMIC_RELAXED);
    case 0xa4:return __atomic_load_n(&q58.local,__ATOMIC_RELAXED);
    case 0xa8:return __atomic_load_n(&q58.served,__ATOMIC_RELAXED);
    case 0xac:return q58.alerts;
    case 0xb0:return sgi58;
    case 0xb4:return target58;
    default:return 0;
    }
}
