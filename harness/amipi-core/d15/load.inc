/* SPDX-License-Identifier: MPL-2.0
 * D15, cold-boot CM5. Fixed RAM payload, no filesystem or eMMC commands.
 * CPU0 owns Ethernet. CPU1 runs the 603e translator and a private RAM disk.
 */
#include "../memory.h"
#ifdef D20
#include "../d20/map.h"
#if defined(DIRECT_HEAPS) && !defined(D34)
#include "../d20/heaps.h"
#endif
#endif
#include "payload.h"
#include <stddef.h>
extern int sha256_vector(size_t,const uint8_t **,const size_t *,uint8_t *);
extern char worker[], translator[],translator_end[];
enum { CHUNK=1408, BLOCKS=(TOTAL+CHUNK-1)/CHUNK, GUEST=11337728 };
#ifdef D22
_Static_assert(MESA_TAR && !PAGES && SEED==4 && TOTAL>GUEST+SEED &&
               TOTAL-GUEST-SEED<=28u*1024*1024, "D22 archive layout");
#endif
static uint8_t received[(BLOCKS+7)/8];
static unsigned remaining=BLOCKS;
static bool accepting,started;
static unsigned temperature;
static uint8_t *const payload=(void*)0x69000000;
#ifdef CORE_2711
#include "../c2/release.h"
#endif
static void prepare_direct(uintptr_t dtb){
#ifdef D20
    if((uintptr_t)screen.base<0x3c000000){report("DISPLAY OVERLAP");return;}
#endif
#ifdef CORE_2711
    if(!screen.base || dtb>=0x40000000 || !prepare_slots((const uint8_t *)dtb,0x40000000-dtb)){
#else
    if(!screen.base || !board_memory((void*)dtb,0x40000000-dtb,PAGES?(TOTAL-0x400000+4095)/4096:0x4c00)){
#endif
        report("RAM MAP FAIL");return;
    }
#if defined(D19) && !defined(D22)
    /* FAT initramfs at 32 MiB. Test profiles use the original UDP fallback. */
    const uint8_t *local=(void*)0x02000000;
    const size_t local_size=TOTAL;
    uint8_t hash[32];
    if(!sha256_vector(1,&local,&local_size,hash) && be(hash)==BOOT_TAG){
        for(unsigned i=0;i<TOTAL;i++)((uint8_t*)payload)[i]=local[i];
        remaining=0;report("LOCAL PPC");
    }
#endif
#ifdef D34
    remaining=0;
#ifdef N5
    report("AMIPI LOADER NVME");
#else
#ifdef DIRECT_CARD
    report("AMIPI LOADER SD/EMMC");
#else
    report("AMIPI LOADER EMMC");
#endif
#endif
#endif
    accepting=true;
    report("RAM LOAD READY");
}
static void clean_range(uintptr_t start,uintptr_t end){
    for(;start<end;start+=64)asm volatile("dc cvac,%0"::"r"(start):"memory");
    asm volatile("dsb sy":::"memory");
}
static void launch(void){
    accepting=false;
#ifdef D34
    /* Bundled Mesa at 4 MiB above DMA. No OS image or UDP upload. */
    const uint8_t *data=(const void*)0x00400000;
    const size_t size=TOTAL-GUEST-SEED;
#else
    const uint8_t *data=payload;
    const size_t size=TOTAL;
#endif
    uint8_t digest[32];
    report("RAM VERIFY");
    if(sha256_vector(1,&data,&size,digest)){report("SHA FAIL");return;}
    for(unsigned i=0;i<32;i++)if(digest[i]!=expected[i]){report("HASH FAIL");return;}
    report("SHA OK");
    if(translator_end-translator>0x100000)return;
    for(uint64_t *p=(void*)0x44000000;p<(uint64_t*)0x69000000;p++)*p=0;
    for(unsigned i=0;i<translator_end-translator;i++)((char*)0x50000000)[i]=translator[i];
#ifndef D34
    for(unsigned i=0;i<GUEST;i++)((uint8_t*)0x44800000)[i]=data[i];
    for(unsigned i=0;i<SEED;i++)((uint8_t*)0x66000000)[i]=data[GUEST+i];
#ifdef D20
    uint32_t *boot=(void*)0x45080530;
    unsigned end=0;
    for(unsigned i=13;i<=17;i++)end+=__builtin_bswap32(boot[i]);
    if(end!=0x4bf00000){report("BOOT AREA FAIL");return;}
#if defined(DIRECT_HEAPS) && !defined(D34)
    if(!direct_heaps((void*)0x44800000)){report("HEAP CHECK FAIL");return;}
    report("HEAPS OK");
#endif
    boot[17]=__builtin_bswap32(__builtin_bswap32(boot[17])+(PPC_LIMIT-end));
    report("RAM EXTENDED");
#endif
#endif
#ifdef D22
    extern void gpu_clock(void);
    gpu_clock();
#ifdef D34
    for(unsigned i=0;i<size;i++)((uint8_t*)0x50800000)[i]=data[i];
#else
    for(unsigned i=0;i<TOTAL-GUEST-SEED;i++)((uint8_t*)0x50800000)[i]=data[GUEST+SEED+i];
#endif
    IO(0x68201060)=__builtin_bswap32(TOTAL-GUEST-SEED);
#endif
    IO(0x68200000)=__builtin_bswap32(PAGES);
    IO(0x68200004)=__builtin_bswap32(0x69000000+GUEST+SEED);
    unsigned info[]={(uintptr_t)screen.base,screen.width,screen.height,screen.pitch,screen.bytes};
    for(unsigned i=0;i<5;i++)IO(DISPLAY_INFO+4*i)=__builtin_bswap32(info[i]);
#ifdef CM5_DATA
    /* launch clears the whole worker area including PORT3 after PCIe probe. */
    publish_fw_id();
    struct port3 *mail=(void*)PORT3;
    mail->state=0;
    __atomic_store_n(&mail->reserved[0],data_probe_stage,__ATOMIC_RELEASE);
#endif
    clean_range(0x44000000,0x69000000+TOTAL);
#ifdef D39
    IO(0x68620000)=0;
    asm volatile("dsb sy":::"memory");
#endif
#if defined(DIRECT_WIFI) && !defined(CM4_MODEL)
    wifi_early();
#endif
#ifdef P2_RP1
    extern void p2_probe(void);
    p2_probe();
#endif
    report("START PPC");
#ifdef BOOT_VERSION
    boot_handoff();
#else
    screen.base=0;
#endif
#ifdef CORE_2711
    started=release_workers((uintptr_t)worker);
    report(started?"SPIN OK":"SPIN FAIL");
#else
#ifdef D18
    {
        register uint64_t a asm("x0")=0xc4000003;
        register uint64_t b asm("x1")=0x200;
        register uint64_t c asm("x2")=(uintptr_t)worker;
        register uint64_t d asm("x3")=0;
        asm volatile("smc #0":"+r"(a),"+r"(b),"+r"(c),"+r"(d)::"memory","cc");
        uint64_t end=counter()+GET(cntfrq_el0)/5;
        while(!a && !IO(0x6820104c) && counter()<end){}
        report(IO(0x6820104c)?"SCAN CPU2":"SCAN CPU1");
    }
#endif
#ifdef D22
    {
        register uint64_t a asm("x0")=0xc4000003,b asm("x1")=0x300;
        register uint64_t c asm("x2")=(uintptr_t)worker,d asm("x3")=0;
        asm volatile("smc #0":"+r"(a),"+r"(b),"+r"(c),"+r"(d)::"memory","cc");
        report(a?"CPU3 FAIL":"CPU3 GL");
    }
#endif
    register uint64_t x0 asm("x0")=0xc4000003;
    register uint64_t x1 asm("x1")=0x100;
    register uint64_t x2 asm("x2")=(uintptr_t)worker;
    register uint64_t x3 asm("x3")=0;
    asm volatile("smc #0":"+r"(x0),"+r"(x1),"+r"(x2),"+r"(x3)::"memory","cc");
    started=x0==0;
    report(started?"PSCI OK":"PSCI FAIL");
#endif
}
static void ingest(uint8_t *dst,const uint8_t *packet,unsigned n){
    if(!accepting || !remaining || n<=5)return;
    unsigned i=be(packet+1);
    if(i>=BLOCKS || n-5!=(i==BLOCKS-1?TOTAL-i*CHUNK:CHUNK))return;
    uint8_t mask=1u<<(i&7);
    if(received[i/8]&mask)return;
    for(unsigned j=0;j<n-5;j++)dst[i*CHUNK+j]=packet[j+5];
    received[i/8]|=mask;
    --remaining;
}
/* Read-only bounded progress, bitmap and guest serial stream. */
static unsigned progress_packet(uint8_t *r,unsigned pos){
    w32(r,remaining);
    w32(r+4,started?IO(0x68201040):0);
    w32(r+8,started?__builtin_bswap32(IO(0x68201044)):0);
    w32(r+12,accepting|(temperature<<8));
    unsigned n=0;
    while(pos<sizeof received && n<480)r[16+n++]=received[pos++];
    return n+16;
}
static unsigned serial_packet(uint8_t *r,unsigned pos){
    unsigned end=started?__builtin_bswap32(IO(0x68210000)):0;
    asm volatile("dmb ishld":::"memory");
    if(end>0xfffc || pos>end)return 0;
    unsigned count=0;
    while(pos<end && count<1024)r[count++]=((volatile uint8_t*)0x68210004)[pos++];
    return count;
}
