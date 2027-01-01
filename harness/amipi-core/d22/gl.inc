/* SPDX-License-Identifier: MPL-2.0
 * CPU1 owns the 603e, CPU3 runs the existing user_host with a private ASID.
 * No 68k execution or guest-accessible GPU register mapping. */
extern unsigned rtg3dV3dPrepare(void),rtg3dV3dQuery(unsigned),v71Query(unsigned);
extern unsigned rtg3dV3dExecute(unsigned,unsigned,void*(*)(unsigned,int),uint8_t*const*);
extern unsigned user_host_port(unsigned,int,unsigned);
extern void user_host_keep(const void*,uintptr_t),user_host_held(int(*)(void));
#define STATE22(off) (*(volatile unsigned*)AT(0x68201000+(off)))
#ifdef DIRECT_W4
#include "../../whdload/w4/irq.inc"
#include "../../whdload/w4/control.inc"
#define RUN22 w4_run
#else
#define RUN22 user_host_held
#endif
#ifndef CM4_MESA
static int ready22;
#endif
uint64_t BPPCRamHost(unsigned a,unsigned n){return direct_span(a,n);}
#if defined(CM4_MESA) || defined(DIRECT_W4)
static void wake_gl(void){
    asm volatile("dsb sy":::"memory");
    STATE22(0x64)=1;
    /* CPU3 polls the physical address with caches off in worker.S.
       DSB alone lets this flag stay dirty until well into User-startup. */
    asm volatile("dc cvac,%0; dsb sy; sev"::"r"(&STATE22(0x64)):"memory");
    uint64_t start=GET(cntpct_el0),limit=GET(cntfrq_el0)/2;
    while(!STATE22(0x68)){
        if(GET(cntpct_el0)-start>=limit){
            say("MESA CPU3 timeout\n");
            return;
        }
    }
    asm volatile("dmb ish":::"memory");
    say("MESA before PPC\n");
}
#endif
#ifdef CM4_MESA
#ifdef CM4_MESA_PROFILE
/* Only expose timing lines from the GL server, never arbitrary client text. */
void cm4_gl_output(const uint8_t *text,uint64_t n){
    static char line[512];
    static unsigned used;
    for(uint64_t i=0;i<n;i++){
        if(text[i]=='\n'){
            line[used]=0;
            const char *prefix="gl server: ";
            unsigned j=0;
            while(prefix[j] && line[j]==prefix[j])j++;
            if(!prefix[j] && line[j]>='0' && line[j]<='9'){
                say(line);put(10);
            }
            used=0;
        }else if(used+1<sizeof line)line[used++]=text[i];
    }
}
void cm4_gl_event(const char *name,const uint64_t *v,unsigned n){
    say(name);
    for(unsigned i=0;i<n;i++)hex(v[i]);
    put(10);
}
void cm4_gl_profile(const uint64_t *v,unsigned n){cm4_gl_event("GLPROF ",v,n);}
#endif
static void gl_init(void){
    if(!STATE22(0x60))return;
    user_host_keep(AT(0x50800000),STATE22(0x60));
    wake_gl();
}
#else
static void *gl_guest(unsigned va,int wr){
    unsigned pa=video_translate(va);
    return pa?(void*)AT(pa):NULL;
}
static unsigned gpu_port(struct Video *v,unsigned off,unsigned val,int wr){
    static unsigned addr,len,status,query;
    if(!ready22)return 0;
    if(off==0x44){if(wr)addr=val;return addr;}
    if(off==0x50){if(wr)query=val;return rtg3dV3dQuery(query);}
    if(off==0x4c)return status;
    if(wr){
        len=val;
        if(v->mapped!=4096){status=1;return len;}
        uint64_t fpsr=GET(fpsr),fpcr=GET(fpcr);
        status=rtg3dV3dExecute(addr,len,gl_guest,gpu_pages);
        SET(fpcr,fpcr);SET(fpsr,fpsr);
        if(status){say("W3D err ");hex(status);put(10);}
    }
    return len;
}
static void wait_us(unsigned n){
    uint64_t end=GET(cntpct_el0)+GET(cntfrq_el0)*n/1000000;
    while(GET(cntpct_el0)<end){}
}
void bcm2712_v3d_reset(void){
    volatile unsigned *tee=(void*)0xffffffb00000cc00ull,*ree=(void*)0xffffffb00000c800ull;
    *tee=__builtin_bswap32(1u<<29);
    for(unsigned i=0;i<10000 && (__builtin_bswap32(*tee)&15);i++)wait_us(10);
    *ree=__builtin_bswap32(4);
    for(unsigned i=0;i<10000;i++){
        unsigned st=__builtin_bswap32(*ree)&15;
        if(st!=1 && st!=2)break;
        wait_us(10);
    }
    asm volatile("dsb sy":::"memory");
}
static void gl_init(void){
    if(!STATE22(0x6c)){say("NO GPU CLOCK\n");return;}
    bcm2712_v3d_reset();
    unsigned rc=rtg3dV3dPrepare();
    say("V3D prepare ");hex(rc);hex(v71Query(1));put(10);
    if(rc)return;
    ready22=1;
    user_host_keep(AT(0x50800000),STATE22(0x60));
#ifdef DIRECT_W4
    wake_gl();
#else
    asm volatile("dsb sy":::"memory");
    STATE22(0x64)=1;
    asm volatile("dsb sy; sev":::"memory");
#endif
}
#endif
void setup_gl(void){
    *(uint64_t*)0x53109008=0x40000705;
    SET(ttbr0_el1,0x53109000);SET(ttbr1_el1,0x53101000);
    SET(mair_el1,0x44ff04);SET(tcr_el1,0x2b5193519ull);
    asm volatile("dsb sy; isb; tlbi vmalle1; dsb sy; isb":::"memory");
    SET(sctlr_el1,GET(sctlr_el1)|0x1005);
    asm volatile("isb");
}
int gl_map(uint64_t root,uintptr_t va,uint64_t d,uint64_t n){
    /* 4 KiB leaves also for the 2 MiB chunks. Separate pool on CPU3. */
    if((n!=4096 && n!=0x200000) || va>=0x10000000 || (va&4095))return -1;
    for(unsigned i=0;i<n;i+=4096){
        uint64_t *p=slot(root,va+i,1);
        if(*p){*p=0;invalidate(root,va+i);}
        *p=(d+i)|3;
    }
    asm volatile("dsb ishst; isb":::"memory");
    return 0;
}
unsigned pi5_rtg_size(void){return ((struct Video*)AT(0x68100000))->reg[3];}
void pi5_rtg_hole_off(void){STATE22(0x70)=0;}
volatile uint8_t *pi5_rtg_hole(unsigned x,unsigned y,unsigned w,unsigned h,unsigned *pitch){
    unsigned mode=pi5_rtg_size(),cols=mode>>16,rows=mode&65535;
    if(!w||!h||cols>1920||rows>1080||w>cols||h>rows||x>cols-w||y>rows-h)return NULL;
    *pitch=7680;
    STATE22(0x74)=(x<<16)|y;
    STATE22(0x78)=(w<<16)|h;
    asm volatile("dmb ishst":::"memory");
    STATE22(0x70)=mode;
    return (uint8_t*)AT(0x52400000)+y*7680+4*x;
}
volatile uint8_t *pi5_rtg_whole(unsigned w,unsigned h,unsigned *pitch){
    if(!w || !h || w>1920 || h>1080)return NULL;
    *pitch=7680;
    STATE22(0x74)=0;
    STATE22(0x78)=(w<<16)|h;
    asm volatile("dmb ishst":::"memory");
    STATE22(0x70)=~0u;
    return (void*)AT(0x52400000);
}
#ifdef CM4_MESA
#include "../c2/activity.h"
static int gl_pulse4(void){
    static uint64_t next;
    uint64_t now=GET(cntpct_el0);
    if(now>=next){
        next=now+GET(cntfrq_el0)/100;
        struct Activity4 *a=(void*)AT(ACTIVITY4_PA);
        __atomic_store_n(&a[3].stamp,now,__ATOMIC_RELEASE);
    }
    return 0;
}
#endif
void gl_loop(void){
#if defined(D58) && defined(DIRECT_W4)
    /* Publish the worker before acknowledging readiness to the PPC core. */
    __atomic_store_n(&q58.worker,1,__ATOMIC_RELEASE);
#endif
#if defined(CM4_MESA) || defined(DIRECT_W4)
    say("MESA CPU3 ready\n");
    asm volatile("dmb ishst":::"memory");
    STATE22(0x68)=1;
#else
    STATE22(0x68)=1;
    say("MESA CPU3 ready\n");
#endif
#ifdef D58
#ifndef DIRECT_W4
    __atomic_store_n(&q58.worker,1,__ATOMIC_RELEASE);
#endif
    for(;;){
        service58(1);
        RUN22(NULL);
        if(state58()!=QUEUED58)__asm__ volatile("wfe":::"memory");
    }
#else
#ifdef CM4_MESA
    for(;;){
        gl_pulse4();
        asm volatile("wfe":::"memory");
        RUN22(gl_pulse4);
    }
#else
    for(;;){asm volatile("wfe":::"memory");RUN22(NULL);}
#endif
#endif
}

static unsigned gl_display(unsigned i,unsigned val,int wr){
    static unsigned pos;
    unsigned width=STATE22(4),height=STATE22(8),stride=STATE22(12),b=STATE22(16);
    if(i==59)return width<<16|height;
    if(wr){pos=val;return 0;}
    unsigned x=pos>>16,y=pos&65535;
    if(x>=width || y>=height || (b!=2 && b!=4))return 0xff000000;
    volatile uint8_t *p=(volatile uint8_t*)AT(STATE22(0))+y*stride+x*b;
    if(b==4)return __builtin_bswap32(*(volatile uint32_t*)p)&0xffffff;
    unsigned c=__builtin_bswap16(*(volatile uint16_t*)p);
    return ((c&0xf800)<<8)|((c&0x7e0)<<5)|((c&31)<<3);
}
