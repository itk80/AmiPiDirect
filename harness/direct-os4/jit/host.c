/* SPDX-License-Identifier: MPL-2.0
 * Private virt EL1 port. Physical and executable aliases belong to this VM only. */
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "globals.h"
#include "tlsf.h"
#include "../../amipi-core/classic_bus.h"
#include "../blit.h"
#ifdef D30
#include "../../amipi-core/d30/audio.h"
#define A30 ((struct Audio30*)AT(AUDIO_PA))
#endif
#include "../../amipi-core/platform.h"
#ifdef D20
#include "../../amipi-core/d20/map.h"
#endif
#define HI 0xffffff9000000000ull
#define AT(pa) ((uint64_t *)(HI+(pa)))
#define GET(r) ({uint64_t x; asm volatile("mrs %0," #r:"=r"(x)); x;})
#define SET(r,x) asm volatile("msr " #r ",%0"::"r"((uint64_t)(x)):"memory")
#define JIT 0xffffffe200000000ull
#define TBL(a) (((a)>>30)&511)
#define PAGE 0x0000fffffffff000ull
void setup(void)
{
    uint64_t *lo=(void*)0x53100000,*hi=(void*)0x53101000;
    lo[1]=0x40000705;
#ifdef D20
    hi[TBL(HI)]=0x53106003;
    for(unsigned i=0;i<512;i++)
        ((uint64_t*)0x53106000)[i]=(i<<21)|((i>=2 && i<480)?0x705:0x701);
#else
    hi[TBL(HI)]=0x701;
#endif
    hi[TBL(HI+0x40000000)]=0x40000705;
    hi[1]=0x40000705;
    hi[TBL(JIT)]=0x53102003;
    hi[TBL(JIT+(1ull<<36))]=0x53103003;
    for (unsigned i=0;i<32;i++) {
        ((uint64_t*)0x53102000)[i]=0x60000705+(i<<21);
        ((uint64_t*)0x53103000)[i]=0x60000785+(i<<21);
    }
#ifdef D12
    /* Separate JIT store and fetch aliases. */
    for(unsigned i=0;i<32;i++)((uint64_t*)0x53102000)[i]|=3ull<<53;
#endif
    SET(ttbr0_el1,lo); SET(ttbr1_el1,hi);
#ifdef D22
    SET(mair_el1,0x44ff04);
#ifndef CM4_MESA
    hi[TBL(0xffffffb000000000ull)]=0x53107003;
    *(uint64_t*)0x53107000=0x53108003;
    for(unsigned i=0;i<10;i++)
        ((uint64_t*)0x53108000)[i]=(0x1002000703ull+((i<4?i:i+4)<<12))|(3ull<<53);
    ((uint64_t*)0x53108000)[12]=0x1002030703ull|(3ull<<53);
#endif
#else
    SET(mair_el1,0xff04);
#endif
#ifdef CM4_RUN
    /* BCM2711 GIC is in the top GiB, separate from the RAM banks. */
    hi[TBL(HI+GICD_PA)]=0xc0000701ull|(3ull<<53);
#endif
#ifdef CORE_2712
#ifdef D17
    /* Map only SDHCI as device memory for the BE storage adapter. */
    hi[TBL(0xffffffa000fff000ull)]=0x53104003;
    ((uint64_t*)0x53104000)[7]=0x53105003;
    ((uint64_t*)0x53105000)[511]=0x1000fff703ull|(3ull<<53);
#endif
    hi[TBL(HI+GICD_PA)]=0x1040000701ull|(3ull<<53);
    SET(tcr_el1,0x2b5193519ull);
#else
    SET(tcr_el1,0xb5193519);
#endif
    asm volatile("dsb sy; isb; tlbi vmalle1; dsb sy; isb":::"memory");
    SET(sctlr_el1,GET(sctlr_el1)|0x1005);
    asm volatile("isb");
}
static void put(char c){
#ifdef D15
    volatile unsigned *index=(void*)AT(0x68210000);
    volatile unsigned char *data=(void*)AT(0x68210004);
    unsigned pos=*index;
    if(pos<0xfffc){
        data[pos]=c;
        asm volatile("dmb ishst":::"memory");
        *index=pos+1;
    }
    return;
#endif
#ifdef CORE_2712
    volatile uint32_t *u=(void*)AT(UART_PA);
    unsigned timeout=100000;
    while(__builtin_bswap32(u[6])&32)if(!--timeout)return;
    *u=__builtin_bswap32((uint8_t)c);
#else
    *(volatile uint8_t*)(HI+UART_PA)=c;
#endif
}
static void say(const char*s){while(*s)put(*s++);}
static void hex(uint64_t a){for(int i=60;i>=0;i-=4) put("0123456789abcdef"[(a>>i)&15]);put(' ');}
static void stop(void){say("STOP\n");for(;;)asm volatile("wfe");}
#ifdef RTG_STATS
static unsigned stat_faults,stat_mem,stat_far[4096];    /* data aborts and where: read through the card's port */
#endif
uint64_t ppc_real_ttbr;
uint8_t host_flags;
extern void *tlsf;
void kprintf(const char*s,...){(void)s;}
extern void bzero(void*,size_t);
void *alloc(size_t n) asm("_Znwm");
void *alloc(size_t n){void*p=tlsf_malloc(tlsf,n);if(!p)stop();return p;}
void *array(size_t n) asm("_Znam");
void *array(size_t n){return alloc(n);}
void release(void*p,size_t n) asm("_ZdlPvm");
void release(void*p,size_t n){tlsf_free(tlsf,p);}
uintptr_t mmu_virt2phys(uintptr_t a){return a-HI;}
uint64_t mmu_user_desc(uintptr_t a,uint64_t *sz){
    *sz=4096;
    if(a>=0xfff00000 && a<=0xffffffff) a-=0xb4000000;
    else if(a<0x200000) a+=0x4c000000;
#ifdef D20
    else if(a>0xffffffffu || !(a=direct_pa(a)))return 0;
#else
    else if(a<0x44000000 || a>=0x4bf00000) return 0;
#endif
    return (a&PAGE)|0x704;
}
#ifdef D26
#include "../../amipi-core/d26/probe.h"
static struct Profile26 profile;
static unsigned sample26[65536],kernel26[16384],port26[64],collect26;
static uint64_t draw26,io26;
#define NOW26() GET(cntpct_el0)
static void frame26(void);
#endif
#ifdef DIRECT_W4
#include "../../whdload/w4/layout.h"
#include "../../whdload/w4/pages.inc"
#endif
static uint64_t table(void){
#ifdef D22
#ifdef W4_MODEL
    if(1){
#elif defined(CORE_2711)
    if((GET(mpidr_el1)&255)==3){
#else
    if(((GET(mpidr_el1)>>8)&255)==3){
#endif
        static unsigned gl=0x53110000;
#ifdef DIRECT_W4
        if(gl>=W4_L2)stop();
#else
        if(gl>=0x53200000)stop();
#endif
        gl+=4096;return gl-4096;
    }
#endif
    static unsigned p=0x53200000;
#ifdef D22
    if(p>=0x53fff000)stop();
#else
    if(p>=0x58000000)stop();
#endif
    p+=4096;
    return p;
}
uint64_t mmu_ttbr_new(int id){
    uint64_t r=table()|((uint64_t)id<<48);
#ifdef DIRECT_W4
    if(id==0x21)w4_root=r;
#endif
    return r;
}
static uint64_t *slot(uint64_t root,uintptr_t va,int create){
    for(int shift=30;;shift-=9){
        uint64_t *p=AT(root&PAGE)+((va>>shift)&511);
        if(shift==12)return p;
        if(!*p){if(!create)return NULL;*p=table()|3;}
        root=*p;
    }
}
static void invalidate(uint64_t r,uintptr_t a){
    uint64_t v=(r&0xffff000000000000ull)|(a>>12);
    asm volatile("dsb ishst; tlbi vae1,%0; dsb ish; isb"::"r"(v):"memory");
}
int mmu_root_map(uint64_t r,uintptr_t a,uint64_t d,uint64_t size){
#ifdef D22
#ifdef DIRECT_W4
    if((r>>48)==0x21)return -1; /* demand only, never expose arbitrary shared pages */
#endif
    if((r>>48)==0x20){
        extern int gl_map(uint64_t,uintptr_t,uint64_t,uint64_t);
        return gl_map(r,a,d,size);
    }
#endif
    if(size!=4096)stop();
    uint64_t *p=slot(r,a,1);
    if(*p){*p=0;invalidate(r,a);}
    *p=d|3;asm volatile("dsb ishst; isb":::"memory");return 0;
}
void mmu_root_unmap(uint64_t r,uintptr_t a,uint64_t n){
#ifdef D26
    if(n==4096)profile.pages++;
    uint64_t then=NOW26();
#endif
    if(n==4096){uint64_t*p=slot(r,a,0);if(p&&*p){*p=0;invalidate(r,a);}return;}
    for(uintptr_t v=a;v<a+n;v+=0x200000){
        uint64_t*p=slot(r,v,0);if(p){
#ifdef D26
            profile.tables++;
#endif
            bzero(p,4096);
        }
    }
    asm volatile("dsb ishst; tlbi aside1,%0; dsb ish; isb"::"r"(r&0xffff000000000000ull):"memory");
#ifdef D26
    profile.broad+=NOW26()-then;profile.ranges++;
#endif
}
static volatile uint8_t *cpu;
#ifdef D58
#define SEND58(route) (*(volatile uint32_t*)(HI+GICD_PA+0xf00)=__builtin_bswap32(route))
#endif
#include "disk.inc"
#ifdef D11
static unsigned video_translate(unsigned va){
    return dma_page(direct_sr(cpu,16),direct_sr(cpu,va>>28),va,group);
}
#if defined(D22) || defined(CM4_COMP)
#define DIRECT_GPU_PAGES
#endif
#ifdef D31
#include "../../amipi-core/d31/host.inc"
#endif
#include "rtg.h"
#ifdef CM4_COMP
#include "../../amipi-core/c2/compose.h"
#ifdef CM4_V42
#include "../../amipi-core/c2/v42.inc"
#endif
#endif
#if defined(D19) || defined(CM4_RUN)
#ifdef D22
#include "../../amipi-core/d22/gl.inc"
#ifdef D26
static void frame26(void){
    static unsigned last;
    unsigned count=rtg3dV3dQuery(0x712b);
    if(count==last)return;
    last=count;
    unsigned phase=phase26(count);
    if(phase!=32 && phase!=928)return;
    profile.time=NOW26();
    collect26=0;
    if(phase==32){
        bzero(sample26,sizeof sample26);
        bzero(kernel26,sizeof kernel26);
        bzero(port26,sizeof port26);
        draw26=io26=0;
        collect26=1;
    }else{
        say("PORT26 ticks rect io ");hex(draw26);hex(io26);put(10);
        for(unsigned i=0;i<64;i++)if(port26[i]){
            say("RTG26 ");hex(i*4);hex(port26[i]);put(10);
        }
        for(unsigned i=0;i<65536;i++)if(sample26[i]>=100){
            say("PC26 ");hex(i<<16);hex(sample26[i]);put(10);
        }
        for(unsigned i=0;i<16384;i++)if(kernel26[i]>=100){
            say("K26 ");hex(0x44800000u+(i<<2));hex(kernel26[i]);put(10);
        }
    }
    profile.encode=rtg3dV3dQuery(0x7125);
    profile.bin=rtg3dV3dQuery(0x7126);
    profile.render=rtg3dV3dQuery(0x7127);
    profile.copy=rtg3dV3dQuery(0x7129);
    profile.other=rtg3dV3dQuery(0x712a);
    profile.triangles=rtg3dV3dQuery(0x7122);
    say("D26 ");hex(count);hex(GET(cntfrq_el0));
#define FIELD(x) hex(profile.x)
    FIELD(time);FIELD(exceptions);FIELD(irq);FIELD(broad);FIELD(gpu);
    FIELD(aborts);FIELD(pages);FIELD(ranges);FIELD(tables);FIELD(ticks);
    FIELD(jit);FIELD(calls);FIELD(dec);FIELD(io);FIELD(encode);FIELD(bin);
    FIELD(render);FIELD(copy);FIELD(other);FIELD(triangles);
#undef FIELD
    put(10);
}
#endif
#endif
#include "../../amipi-core/d19/ports.inc"
#endif
#ifdef CORE_DISPLAY
#include "scan.h"
static void refresh(void){
    static unsigned row,frames;
    uint32_t *p=(void*)AT(DISPLAY_INFO);
#ifdef D18
    if(*(volatile unsigned*)AT(0x6820104c))return;
#endif
    if(!p[0])return;
    struct Video *v=(void*)AT(0x68100000);
    row=scan_rows(v,(void*)AT(p[0]),p[1],p[2],p[3],p[4],row,4);
    if(row==~0u){
        asm volatile("dsb sy":::"memory");
        row=0;
#ifdef D15
        *(volatile unsigned*)AT(0x68201044)=frames+1;
#endif
        if(!frames++)say("PASS RTG first scan\n");
    }
}
#endif
#ifdef D27
#include "../../amipi-core/d27/scan.h"
#endif
#ifdef D32
#include "../../amipi-core/d32/comp.h"
extern unsigned rtgComposite(const unsigned *,void *(*)(unsigned,int),uint8_t *const *);
static unsigned submit32(const unsigned *cmd){
    uint64_t fpsr=GET(fpsr),fpcr=GET(fpcr);
    unsigned rc=rtgComposite(cmd,gl_guest,gpu_pages);
    SET(fpcr,fpcr);SET(fpsr,fpsr);
    return rc;
}
#endif
#ifdef CM4_E78
static unsigned tick78(void){
    uint64_t t;
    asm volatile("isb; mrs %0,cntpct_el0":"=r"(t)::"memory");
    return t;
}
#define TICK78 tick78
#include "../../cm4-e78/probe.h"
#endif
static unsigned rtg(unsigned off,unsigned val,int wr){
#ifdef D27
#ifdef D28
    if(off==0x68 && wr){say("DEMO28 ");hex(val);put(10);return 0;}
#endif
    if(off==SCAN_PORT || off==SCAN_PORT+4)
        return scan_read(off,*(volatile unsigned*)AT(0x68201044),
                         *(volatile unsigned*)AT(0x6820104c),wr);
#endif
#ifdef D30
    static unsigned sel30;
    if(off>=0xdc && off<=0xec)return port30(A30,off,val,wr,&sel30);
#endif
    struct Video *v=(void*)AT(0x68100000);
#ifdef RTG_STATS
    /* For measurements: ticks of the last frame's copy and of the longest of 60, rectangles drawn and refused */
    static unsigned draw_ticks,draw_kib;
    if(wr && off==0x68){*(volatile unsigned*)AT(0x68201088)=val;return 0;}     /* 1: the display core rests */
    extern unsigned stat_ring[65536],stat_n;
    static unsigned sel;        /* 0x6c written: n+1 reads sample n there, 65537 their count, ~0 forgets them */
    if(wr && off==0x6c){if(val==~0u)stat_n=val=0;sel=val;return 0;}
#ifdef CM4_E78
    if(!wr && off==0x6c && (sel>>16)==0xe778)return run78(v,sel&65535);
#endif
#ifdef CM4_E9_AB
    if(!wr && off==0x6c && sel>=0xe7090001u && sel<=0xe7090004u){
        copy_mode4=sel&7;return 0xe900+copy_mode4;
    }
#endif
#ifdef CM4_RUN
#ifdef CM4_HVS
    if(!wr && off==0x6c && sel==0xe1340041u){
        *(volatile unsigned*)AT(0x68201efc)=__builtin_bswap32(1u);
        return 1;
    }
#endif
    if(!wr && off==0x6c && (sel>>6)==(0xe1340000u>>6))
        return __builtin_bswap32(((volatile unsigned*)AT(0x68201e00))[sel&63]);
#endif
    if(!wr && off==0x6c && sel)return sel<=65536?stat_ring[sel-1]:sel==65537?stat_n:sel==0x30000?stat_faults:sel==0x30001?stat_mem:sel==0x30002?*(volatile unsigned*)AT(0x68201000):stat_far[sel&4095];
    if(!wr && off>=0x68 && off<=0x7c)
        return off==0x68?*(volatile unsigned*)AT(0x68201080):off==0x6c?*(volatile unsigned*)AT(0x68201084):
               off==0x70?v->draws:off==0x74?v->rejected:off==0x78?draw_ticks:draw_kib;
    uint64_t t0;asm volatile("mrs %0,cntpct_el0":"=r"(t0));
#endif
#ifdef CM4_COMP
    static unsigned args4[9],query4;
    if(off>=0xa0 && off<=0xd0)return comp32(args4,off,val,wr,v->mapped,submit4);
    if(off==0x50){
        if(wr)query4=val;
        if(query4>=0x7150 && query4<=0x715a)return comp4stats[query4-0x7150];
#ifndef CM4_V42
        return 0;
#endif
    }
#ifdef CM4_V42
#ifdef DIRECT_W4
    if(off>=0x44 && off<=0x50 && w4_busy())return off==0x4c?1:0;
#endif
    if(off>=0x44 && off<=0x50)return gpu_port(v,off,val,wr);
#endif
#endif
#ifdef D18
    static unsigned epoch;
    volatile unsigned *seq=(void*)AT(0x68201050);
    int change=wr && off>=8 && off<=28;
    if(change){*seq=__builtin_bswap32(++epoch);asm volatile("dmb ishst":::"memory");}
#if defined(CM4_HVS) || defined(CM5_HVS)
    /* Halt publication during a VRAM page replacement. CPU2 detaches
     * the old list and waits for the next field before releasing it. */
    if(change && off==8){
        volatile unsigned *lease=(void*)AT(0x68201ef8);
        asm volatile("dmb ish":::"memory");
        if(*lease){
            uint64_t limit=GET(cntpct_el0)+GET(cntfrq_el0)/12;
            while(*lease && GET(cntpct_el0)<limit)asm volatile("yield");
            if(*lease){
                v->reg[2]=v->reg[7]=0;v->misses++;
                __atomic_store_n(seq,__builtin_bswap32(++epoch),__ATOMIC_RELEASE);
                return 0;
            }
        }
    }
#endif
#endif
#ifdef D22
#ifdef D32
    static unsigned args32[9];
    if(off>=0xa0 && off<=0xd0)return comp32(args32,off,val,wr,v->mapped,submit32);
#endif
#ifdef DIRECT_W4
    if(off>=0x44 && off<=0x50 && w4_busy())return off==0x4c?1:0;
#endif
    if(off>=0x44 && off<=0x50)return gpu_port(v,off,val,wr);
#endif
    unsigned result=video_io(v,off,val,wr);
#ifdef RTG_STATS
    if(wr && off==0x3c){        /* time and size of the rectangles the firmware draws */
        uint64_t t1;asm volatile("mrs %0,cntpct_el0":"=r"(t1));
#ifdef CM4_E78
        record78(v,val,v->reg[15]);
#endif
        draw_ticks+=t1-t0;draw_kib+=(uint64_t)v->reg[12]*v->reg[13]>>10;
    }
#endif
#ifdef D18
    if(change){asm volatile("dmb ishst":::"memory");*seq=__builtin_bswap32(++epoch);}
#endif
    /* Page flips repeat ENABLE every frame. Reserve space for later faults. */
    static unsigned rtg_reports;
    if(rtg_reports<16 && ((!wr&&!off)||(wr&&off==8&&(v->misses==1||v->mapped==4096))||(wr&&off==28))){
        rtg_reports++;
        say("RTG ");hex(off);hex(val);hex(v->mapped);hex(v->misses);hex(v->reg[3]);hex(v->reg[4]);put(10);
    }
    return result;
}
#endif
#ifdef D13
#include "../../amipi-core/rp_model.h"
static struct peer board;
static struct rp_link transport;
static unsigned cia_ops,custom_ops;
#define bus board.amiga
static unsigned host_ipl(void){
    struct rp_gpio *g=&board.pins;
    if(!connected(&board)){rp_stop(&transport);say("RP RESET ");stop();}
    /* Two consecutive virtual RIO samples, no physical settling delay. */
    rio_ipl(g,rio_read(g,bus_ipl(&bus)));
    return rio_ipl(g,rio_read(g,bus_ipl(&bus)));
}
#ifdef RP_PROBE
static unsigned recovered;
#endif
static bool host_cycle(uint64_t now,unsigned addr,unsigned size,bool write,unsigned *v){
    if((addr&0xfffff0ffu)==0xbfe001 && size==1)cia_ops++;
    else if(addr>=0xdff000 && addr<=0xdff200-size &&
            (size==1 || ((size==2 || size==4) && !(addr&1))))custom_ops++;
    else return false;
    board.now=now;
#ifdef RP_PROBE
    unsigned saved=board.writes;
    bool inject=addr==0xdff182 && write && size==2 && (*v&65535)==0x6a5a;
    if(inject)board.lose_after_write=saved+1;
#endif
    unsigned err=rp_cycle(&transport,addr,size,write,v);
#ifdef RP_PROBE
    if(inject){
        if(err!=RP_TIMEOUT || transport.active || board.owns_dma || board.pins.out ||
           br16(bus.custom,0x182)!=0x6a5a ||
           rp_cycle(&transport,addr,size,true,v)!=RP_OFFLINE ||
           rp_start(&transport,transport.io) || board.status_count!=15 ||
           board.writes!=saved+1 || br16(bus.custom,0x182))semi(0x20,0x20026,2,0);
        recovered++;
        return false; /* never dispatch side effects again */
    }
#endif
    if(err){say("RP ERROR ");hex(err);hex(addr);stop();}
    return true;
}
#else
static struct ClassicBus bus;
#define host_ipl() bus_ipl(&bus)
#define host_cycle(...) bus_cycle(&bus,__VA_ARGS__)
#endif
static struct BusGate gate={.mask=7};
extern void InitPPC(void),StartupPPC(void);
extern void (*ctors[])(void),(*endctors[])(void);
void start_be(void){
#ifdef D19
    *(volatile unsigned*)AT(0x68201040)=__builtin_bswap32(2);
#endif
    say("AmiPi Core BE JIT 603e\n");
    direct_jit_base=(void*)JIT;
    tlsf=tlsf_init_with_memory(AT(0x58000000),0x4000000);
    for(void (**p)(void)=ctors;p<endctors;p++)(*p)();
#ifdef D13
    board.chip=(uint8_t*)AT(0x4c000000);
    board.rc.chip=0x20001927;
    board.regs=(struct rp_regs){&board,rd,wr,16};
    if(rp_start(&transport,(struct rp_io){&board,stage,mail,send,poll,ring}))stop();
    say("D13 RP1 model ready\n");
#else
    bus_reset(&bus,0);
#endif
#ifndef RP_PROBE
    disk_init();
#else
    (void)disk_init;
#endif
#ifdef D22
    gl_init();
#endif
    InitPPC(); StartupPPC();stop();
}
#define READ(N) uint##N##_t cache_read_##N(int type,uint32_t a){return *(uint##N##_t*)(uintptr_t)a;}
READ(8) READ(16) READ(32) READ(64)
static unsigned transactions,dec,ext;
#include "../../amipi-core/d15/timebase.h"
static uint64_t ns(void){return elapsed_ns(GET(cntpct_el0),GET(cntfrq_el0));}
#define GIC(a) (*(volatile uint32_t*)(HI+(a)))
void direct_poll(volatile uint8_t *ctx,unsigned pc){
    if(cpu)return;
    cpu=ctx;
#ifdef D58
    /* Banked ITARGETSR0 identifies this CPU. Keep timer recovery if absent. */
    target58=route58(__builtin_bswap32(GIC(GICD_PA+0x800))&255);
    if(target58)((volatile uint8_t*)(HI+GICD_PA+0x400))[SD_SGI58]=0x80;
#endif
    GIC(GICD_PA+0x418)=0x80808080;
    GIC(GICD_PA+0x100)=__builtin_bswap32((1u<<27)|(1u<<30));
    SET(cntv_tval_el0,GET(cntfrq_el0)/1000);
    SET(cntv_ctl_el0,1);
    asm volatile("isb; msr daifclr,#2":::"memory");
    say("PPC entry ");hex(pc);put(10);
}
#if (defined(D10) && !defined(D12)) || defined(D16) || defined(CM4_RUN)
#include "input.inc"
#endif
void tick(unsigned pc){
    volatile uint8_t *ctx=cpu;
#ifdef D26
    uint64_t t0=NOW26();
#endif
    unsigned iar=GIC(GICC_PA+12);
    unsigned id=__builtin_bswap32(iar)&1023;
    if(id==27) SET(cntv_tval_el0,GET(cntfrq_el0)/1000);
    if(id==30){SET(cntp_ctl_el0,0);ctx[420]=1;dec++;}
    asm volatile("isb");
    GIC(GICC_PA+16)=iar;
    static unsigned n;
#ifdef D58
    if(id==SD_SGI58){
        sgi58++;
        if(wake58())bus.intreq|=8;
        ctx[418]=gate_line(&gate,host_ipl());
        return;
    }
#endif
#ifdef DIRECT_RTG_VBL
    bus_scan(&bus,ns(),*(volatile unsigned*)AT(0x68201044));
#endif
    bus_sync(&bus,ns());
#ifdef D12
#ifdef CORE_DISPLAY
    if(id==27)refresh();
#ifdef D16
    if(id==27){
        input_tick(ns());
#ifdef D30
        static unsigned last30[4];
        bus.intreq|=irqs30(A30,last30);
#endif
#ifdef D22
        if(net_wakeup())bus.intreq|=8;
#ifdef D58
        if(wake58())bus.intreq|=8;
#endif
#endif
        *(volatile unsigned*)AT(0x68201048)=prompts;
        static uint64_t check;
        if(prompts>=3 && prompts<7 && ns()>check && rx.in==rx.out){
            check=ns()+10000000000ull;
            queue_op(&rx,true,'?');queue_op(&rx,true,10);
        }
    }
#endif
#endif
#ifdef CM4_RUN
    if(id==27){
        input_tick(ns());
        volatile unsigned *stats=(void*)AT(0x68230010);
        stats[0]=n;stats[1]=dec;stats[2]=ext;stats[3]=reads;stats[4]=writes;stats[5]=transactions;
        stats[6]=cow_hits;stats[7]=cow_used;stats[8]=errors4;
    }
#else
    if(id==27 && prompts>=3 && !(__builtin_bswap32(GIC(UART_PA+24))&16)){
        uint8_t c=__builtin_bswap32(GIC(UART_PA));
        queue_op(&rx,true,c==13?10:c);
    }
#endif
#elif defined(D10)
    if(id==27)input_tick(ns());
#endif

    ctx[418]=gate_line(&gate,host_ipl());
    ext+=ctx[418];
#if defined(D13) && defined(D10)
    static unsigned seen;
    if(prompts>seen){
        seen=prompts;
        say("D13 live cia custom reads ");hex(cia_ops);hex(custom_ops);hex(reads);put(10);
    }
#endif
#if defined(D13) && !defined(RP_PROBE) && !defined(D10)
    if(reads>=2 && !status && cia_ops && custom_ops && ext && dec){
        say("D13 OS4 pc cia custom dec ext reads writes ");
        hex(pc);hex(cia_ops);hex(custom_ops);hex(dec);hex(ext);hex(reads);hex(writes);put(10);
        semi(0x20,0x20026,0,0);
    }
#endif
    if(!prompts && (n<4 || !(n&2047))){say("PC ");hex(pc);hex(transactions);hex(dec);hex(ext);hex(reads);hex(writes);put('\n');}
    n++;
#ifdef D26
    if(collect26 && jit26(GET(elr_el1))){
        sample26[pc>>16]++;
        if((pc>>16)==0x4480)kernel26[(pc&65535)>>2]++;
    }
    profile.ticks++;
    profile.jit+=jit26(GET(elr_el1));
    profile.dec+=id==30;
    profile.irq+=NOW26()-t0;
#endif
}
#ifdef D13
/* The CPU mapping and the model DMA endpoint share exactly one backing store. */
static uint16_t chip_get(uint32_t a){
    unsigned v;
    if(rp_cycle(&transport,a,2,false,&v)){say("RP BLIT read ");stop();}
    return v;
}
static void chip_put(uint32_t a,uint16_t v){
    unsigned word=v;
    if(rp_cycle(&transport,a,2,true,&word)){say("RP BLIT write ");stop();}
}
#else
static uint16_t chip_get(uint32_t a){return *(uint16_t*)(HI+0x4c000000+a);}
static void chip_put(uint32_t a,uint16_t v){*(uint16_t*)(HI+0x4c000000+a)=v;}
#endif
static void custom(unsigned off,unsigned size,unsigned v){
    uint8_t*r=bus.custom;
    if(off==0x5a)r[0x41]=v;
    if(off+size==0x5a || off+size==0x60){
        unsigned ecs=off+size==0x60;
        unsigned w=ecs?br16(r,0x5e)&2047:br16(r,0x58)&63;
        unsigned h=ecs?br16(r,0x5c)&32767:br16(r,0x58)>>6;
        if(!area_blit(r,w?w:(ecs?2048:64),h?h:(ecs?32768:1024),chip_get,chip_put))say("BLIT skip\n");
        bus.intreq|=64;
    }
}
extern int PPCDataAbortBody(uint64_t*,uint64_t,uint64_t,uint64_t*);
#ifdef W5_BRIDGE
#include "../../whdload/w5/bridge.inc"
#endif
void fault(uint64_t *f,uint64_t pc,uint64_t esr,uint64_t a){
#ifdef D26
    uint64_t start26=NOW26();
    profile.aborts++;
#endif
#ifdef RTG_STATS
    stat_faults++;if((a>>16)!=0xf7)stat_far[stat_mem++&4095]=a;      /* the ports apart */
#endif
    static unsigned faults; if(!prompts && !(faults++&0x3ffff)){say("ABORT ");hex(a);hex(pc);hex(f[18]);put(10);}
    if(esr>>26==0x25 && PPCDataAbortBody(f,pc,esr,&a)){
#ifdef D26
        profile.exceptions+=NOW26()-start26;
#endif
        return;
    }
    if(esr>>26==0x25 && a<0x100000000ull){
        unsigned op=__builtin_bswap32(*(uint32_t*)pc),r=op&31,size=1u<<(op>>30);
        int write=!!(esr&64);
        uint32_t v=r==31?0:f[r];
        if(transactions++<30){say("IO ");hex(a);hex(op);hex(v);put('\n');}
#ifdef D11
#if defined(D19) || defined(CM4_RUN)
#ifdef D31
        if((a>>8)==0xf703 && size==4)v=usb31(a&255,v,write);else
#endif
        if((a>>8)==0xf702 && size==4)v=ethernet(a&255,v,write);else
        if((a>>8)==0xf704 && size==4)v=monitor(a&255,v,write);else
#endif
#ifdef W5_BRIDGE
        if(a==0xf70400 && !write && size==4)v=0x41504d4e;else
        if(a>=0xf704c0 && a<=0xf704e8 && size==4)v=w5_access((a&255)>>2,v,write);else
#endif
#ifdef D49_TEST_MONITOR
        /* No sensor samples or carrier on QEMU. Expose the ABI for the GUI only. */
        if(a>=0xf704a0 && a<=0xf704ac && size==4)v=dm_access((a&255)>>2,v,write);else
        if((a>>8)==0xf704 && size==4)v=(!write && a==0xf70400)?0x41504d4e:0;else
#endif
        if((a>>8)==0xf701 && size==4)v=rtg(a&255,v,write);else
#endif
#ifdef RP_PROBE
        if(a==0xf700e8 && write && size==4){
            say("D13 probe result cia custom ");hex(v);hex(cia_ops);hex(custom_ops);put(10);
            if(v!=0x603 || cia_ops!=3 || custom_ops!=14 || recovered!=1)
                semi(0x20,0x20026,1,0);
            say("PASS D13 chip blit IRQ and link recovery without replay\n");
            semi(0x20,0x20026,0,0);
        }
#endif
        if((a>>8)==0xf700) v=disk(a&255,v,write);else
        if((a>>16)==0xf6){
            unsigned reg=(a&255)>>3;
            if(write)gate_write(&gate,reg,v);
            else v=reg==5||reg==6?gate_read(&gate,reg,host_ipl()):reg==1?63:reg==4?25:0;
        }else if(a>=0xbfe801 && a<=0xbfea01 && !write){
            v=(ns()/20000000>>(((a>>8)&3)*8))&255;
        }else if(!host_cycle(ns(),a,size,write,&v))v=0;
        else if(write){
#ifdef D30
            observe30(A30,a,v,size);
#endif
            if(a>=0xdff000)custom(a-0xdff000,size,v);
        }
        if(cpu)cpu[418]=gate_line(&gate,host_ipl());
        if(!prompts && (transactions&262143)==0){say("CIA ");hex(bus.cia[14]);hex(bus.counter);hex(bus.intena);hex(bus.intreq);hex(v);put(10);}
        if(!write && r!=31)f[r]=v;
#ifdef D26
        if(collect26){
            uint64_t dt=NOW26()-start26;
            io26+=dt;
            if((a>>8)==0xf701)port26[(a>>2)&63]++;
            if(a==0xf7013c)draw26+=dt;
        }
        profile.io++;
        if(write && a==0xf70148){
            profile.gpu+=NOW26()-start26;
            profile.calls++;
            frame26();
        }
#endif
        SET(elr_el1,pc+4);return;
    }
    say("FAULT ");hex(pc);hex(esr);hex(a);hex(f[18]);hex(f[30]);stop();
}
