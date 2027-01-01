/* SPDX-License-Identifier: MPL-2.0
 * CM4 SD launch, optional D22 GL host. CPU0 owns GENET, mailbox and SD.
 * CPU1 runs the BE worker. CPU2 scans RTG. CPU3 runs Mesa or parks. */
#include "disk-slot.h"
#include "../../direct-os4/jit/emmc.h"
#include <stddef.h>
#include "release.h"
#include "../d20/map.h"
#include "../d20/heaps.h"
extern char worker[],translator[],translator_end[];
extern int direct_emmc_read(unsigned,unsigned,uint8_t *);
static volatile unsigned *const q4=(void*)0x68230000;
static unsigned size4,reads4,failed4;
static bool live4;
#ifdef PI4_VL805
static bool vl805_4;
#endif
#if defined(CM4_NVBOOT) && !defined(CM4_MODEL)
#define BOOT4_HW
#include "nvboot.inc"
#elif defined(CM4_NVME) && !defined(CM4_MODEL)
#include "nv4.inc"
#endif
static void service4(void){
    if(!live4)return;
#ifdef FW_REQUEST
    fw_poll();
#endif
    unsigned op=q4[0];
    if(op==1 || (op>=4 && op<=FAT4_WRITE)){
        asm volatile("dmb ish":::"memory");
        unsigned first=q4[2],n=q4[3];
        int ok=0;
#ifdef BOOT4_HW
        uint8_t *p=(uint8_t*)(q4+SD4_DATA);
        if(op==1){ok=loader4_read(first,n,p);reads4++;}
        else if(op==4)ok=boot4_write(first,n,p);
#else
        if(op==1){
            ok=n && n<=SD4_BLOCKS && n<=size4 && first<=size4-n &&
                direct_emmc_read(first,n,(uint8_t*)(q4+SD4_DATA));
            reads4++;
        }
#ifdef CM4_RW
#if defined(CM4_DM) && !defined(CM4_MODEL)
        else if(op==FAT4_READ || op==FAT4_WRITE){
            extern int boot_io4(unsigned,unsigned,uint8_t*,unsigned);
            ok=boot_io4(first,n,(uint8_t*)(q4+SD4_DATA),op==FAT4_WRITE);
        }
        else if(op==NV4_READ){
#ifdef CM4_NVME
            if(nv4_range(q4[NV4_CAP],first,n,1) && !failed1)
                ok=nv4_fetch(&nv4_media,q4[NV4_CAP],first,n,(uint8_t*)(q4+SD4_DATA));
#endif
        }
        else if(op==9){
            extern unsigned dm_extra(int);
            ok=dm_extra(1);q4[SD4_FREE]=0;
        }
        else if(op>=6){
            extern int dm_secondary(unsigned,unsigned,uint8_t *,unsigned);
            ok=dm_secondary(first,n,(uint8_t*)(q4+SD4_DATA),op-6);
        }
        else if(op==5){
            extern int dm_store4(unsigned,uint8_t *);
            ok=n==1 && dm_store4(first,(uint8_t*)(q4+SD4_DATA));
        }
#endif
        else if(op==4){
            extern int write2711(unsigned,unsigned,uint8_t *);
            ok=write2711(first,n,(uint8_t*)(q4+SD4_DATA));
        }
#endif
#endif
        if(!ok)failed4++;
        asm volatile("dmb ish":::"memory");
        q4[0]=ok?2:3;
    }
#ifdef CM4_MODEL
    static unsigned pos;
    unsigned end=__builtin_bswap32(IO(0x68210000));
    if(end<=0xfffc)while(pos<end)IO(UART_PA)=*(volatile uint8_t*)(0x68210004ul+pos++);
#endif
}
#ifdef CM4_MESA
/* Raw tar supplied as initramfs at 32 MiB. Copy before EL0 reuses staging.
 * Bind the archive to the exact digest checked when building firmware. */
static int mesa4_load(void){
#include "mesa4.h"
    extern int sha256_vector(size_t,const uint8_t **,const size_t *,uint8_t *);
    const size_t size=TOTAL-11337728-SEED;
    const uint8_t *input=(void*)0x02000000;
    uint8_t *dst=(void*)0x50800000, hash[32];
    const uint8_t *copy=dst;
    if(size>28u*1024*1024)return 0;
    for(size_t i=0;i<size;i++)dst[i]=input[i];
    if(sha256_vector(1,&copy,&size,hash))return 0;
    for(unsigned i=0;i<32;i++)if(hash[i]!=expected[i])return 0;
    IO(0x68201060)=__builtin_bswap32((unsigned)size);
    return 1;
}
#undef PEER
#undef TOTAL
#undef SEED
#undef PAGES
#undef MESA_TAR
#endif
static void run4(const uint8_t *dtb){
#ifdef PI4_VL805
    vl805_4=compatible(dtb,0x200000,"raspberrypi,4-model-b") &&
            !compatible(dtb,0x200000,"raspberrypi,4-compute-module");
#endif
    if(!screen.base || !prepare_slots(dtb,0x200000)){report("RAM MAP BLOCK");return;}
    report("RAM MAP OK");
#ifdef BOOT4_HW
    size4=boot4_open();
    if(!size4)return;
#else
    size4=card2711();
    if(!direct_area(262144,size4)){value("SD SIZE FAIL",size4);return;}
#endif
    uintptr_t bytes=translator_end-translator;
    if(!bytes||bytes>0x100000){report("SIZE FAIL");return;}
    /* DTB below 1 GiB, scanout above 0x3c000000. Never clear either. */
    for(uint64_t *p=(void*)0x44000000;p<(uint64_t*)0x69000000;p++)*p=0;
    uint8_t *ram=(void*)0x44800000;
    int rc=loader34(size4,ram,(void*)0x69000000);
    if(rc){value("LOADER ERROR",rc);return;}
    uint32_t *boot=(void*)0x45080530;
    unsigned end=0;
    for(unsigned i=13;i<=17;i++)end+=__builtin_bswap32(boot[i]);
    if(end!=0x4bf00000||!direct_heaps(ram)){value("HEAP FAIL",end);return;}
    boot[17]=__builtin_bswap32(__builtin_bswap32(boot[17])+PPC_LIMIT-end);
    report("HEAPS OK");
#ifdef CM4_MESA
    report(mesa4_load()?"MESA SHA OK":"MESA ABSENT");
#endif
    for(unsigned i=0;i<bytes;i++)((char*)0x50000000)[i]=translator[i];
    unsigned info[]={(uintptr_t)screen.base,screen.width,screen.height,screen.pitch,screen.bytes};
    for(unsigned i=0;i<5;i++)IO(DISPLAY_INFO+4*i)=__builtin_bswap32(info[i]);
#ifdef BOOT4_HW
    q4[1]=size4;q4[13]=START5;
#else
    extern unsigned start2711(void);
    q4[1]=size4;q4[13]=start2711();
#endif
#ifdef CM4_RW
#if defined(CM4_DM) && !defined(CM4_MODEL)
    extern unsigned dm_extra(int),dm_capacity(void);
    publish_fw_id();
    sd4_publish(q4,dm_extra(0),dm_capacity());
#ifdef CM4_NVME
    /* Leave the Pi 4B VL805 root port alone. Only CM4 exposes this lane. */
    for(unsigned i=0;i<4;i++)q4[NV4_INFO+i]=0;
    q4[NV4_CAP]=compatible(dtb,0x200000,"raspberrypi,4-compute-module")
        ?nv4_start(q4+NV4_INFO):0;
    value("NV4 RO SECTORS",q4[NV4_CAP]);
#endif
#else
    sd4_publish(q4,0,0);
#endif
#ifdef BOOT4_HW
    report("NV4 FLUSH VERIFY");
#else
    report("APSD RW VERIFY");
#endif
    q4[14]=1;
#else
    report("APSD COW");
#endif
    for(uintptr_t a=0x44000000;a<0x69200000;a+=64)asm volatile("dc cvac,%0"::"r"(a):"memory");
    asm volatile("dsb sy":::"memory");
    worker_ack[0]=0;
#if defined(DIRECT_WIFI) && !defined(CM4_MODEL)
    wifi_early();
#endif
    report("START PPC");
#ifdef BOOT_VERSION
    boot_handoff();
#endif
    live4=release_workers((uintptr_t)worker);
    report(live4?"SPIN OK":"SPIN FAIL");
    if(live4){
        uint64_t start=counter();
        while(worker_ack[0]<2 && counter()-start<GET(cntfrq_el0)/2){}
        value("IRQ TEST",worker_ack[0]);
        screen.base=0;
    }
}
