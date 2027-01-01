/* SPDX-License-Identifier: MPL-2.0
 * CPU0 owns SDIO. Only touch the pins on a recognised board with a
 * dedicated, validated radio payload supplied by this boot. */
#include "../../../Hardware/wifi/image.h"
#include "../../../Hardware/wifi/firmware_container.h"
_Static_assert(sizeof(struct DirectNet)<=0x40000,"station arena overlaps network");
static void *station_alloc(uint32_t n){
    static unsigned used;
    if(!n || n>0x80000-used)return 0;
    uintptr_t addr=LINK_PA+0x40000+used;
    used+=(n+63u)&~63u;
    return (void*)addr;
}
static void station_free(void *p){(void)p;} /* one probe per cold boot */
static uint32_t station_read(uintptr_t a){unsigned v=IO(a);fence();return v;}
static void station_write(uintptr_t a,unsigned v){IO(a)=v;fence();}
static uint32_t station_time(void){
    uint64_t t=counter(),hz=GET(cntfrq_el0);
    return (uint32_t)(t/hz*1000000+t%hz*1000000/hz);
}
#ifdef CORE_2711
static int station_property(unsigned tag,unsigned id,unsigned val,unsigned *out){
    static volatile unsigned m[16] __attribute__((section(".dma"),aligned(64)));
    volatile unsigned *mb=(void*)MAILBOX_PA;
    unsigned token=(unsigned)(uintptr_t)m|0xc0000008u;
    m[0]=32;m[1]=0;m[2]=tag;m[3]=8;m[4]=(tag==0x30001 || tag==0x30002)?4:8;m[5]=id;m[6]=val;m[7]=0;
    fence();
    uint64_t end=counter()+GET(cntfrq_el0)/8;
    while(mb[14]>>31)if(counter()>end){value("MB FULL",tag);return -1;}
    mb[8]=token;
    while(counter()<end){
        if((mb[6]&0x40000000)||mb[0]!=token)continue;
        fence();
        if(!radio_valid_reply(tag,id,m[1],m[4],m[5])){
#ifdef WIFI_DIAG
            value("MB TAG",tag);value("MB RESULT",m[1]);value("MB SIZE",m[4]);
            value("MB WORD",m[5]);
#endif
            return 0;
        }
        *out=m[6];
        return 1;
    }
    value("MB TIMEOUT",tag);return -1;
}
#endif
static const char *wifi_probe(void){
    if(!wifi_dtb)return "WIFI E0 DTB";
    struct RadioPlatform p={.wireless=1,.read=station_read,.write=station_write,
        .micros=station_time,.alloc=station_alloc,.release=station_free};
#ifdef CORE_2711
    unsigned bytes=radio_bytes(wifi_dtb,0x200000,1);
    if(!bytes)return "WIFI E1 INITRD";
    if(compatible(wifi_dtb,0x200000,"raspberrypi,4-compute-module")){
#ifdef CM4_WIFI
        p.board=CM4;
#else
        return "WIFI OFF CM4";
#endif
    }
    else if(compatible(wifi_dtb,0x200000,"raspberrypi,4-model-b"))p.board=RPI4B;
    else return "WIFI E0 BOARD";
    p.chip=SOC2711;
    p.property=station_property;
    if(!firmware_mac())return "WIFI E2 MAC";
#else
    unsigned bytes=radio_bytes(wifi_dtb,0x200000,0);
    if(!bytes)return "WIFI E1 INITRD";
    if(compatible(wifi_dtb,0x200000,"raspberrypi,5-compute-module"))p.board=CM5;
    else if(compatible(wifi_dtb,0x200000,"raspberrypi,5-model-b"))p.board=RPI5;
    else return "WIFI E0 BOARD";
    p.chip=(IO(0x107c580000ull)&255)>=0x54?SOC2712_D0:SOC2712_C0;
#endif
    copy6(radio_mac,mac);
    station=radio_boot(&p,(const void*)RADIO_AT,bytes,radio_mac);
    WiFiFirmwareSetInitramfs(0,0);
    return radio_result();
}
static void wifi_early(void){
#if defined(WIFI_DIAG) && CM4_PEER
    report("RADIO TEST W4B");
#endif
    report("WIFI PROBE");
    report(wifi_probe());
#ifdef WIFI_DIAG
    /* Before worker release. No active guest, disk or audio polling yet. */
    uint64_t until=counter()+6*GET(cntfrq_el0);
    if(station){
        /* Only the count is reported. Never print names, keys or frames. */
        extern int WiFiScan(struct SDIO *);
        extern int WiFiStatus(uint8_t *);
        uint8_t scan[WIFI_STATUS_SIZE];
        if(WiFiScan(station))report("WIFI SCAN FAIL");
        else {
            WiFiStatus(scan);
            unsigned n=be(scan+48);
            char line[]="WIFI OK 00 SSIDS";
            line[8]+=(n/10)%10;line[9]+=n%10;
            report(line);
        }
        radio_clear(scan,sizeof(scan));
    }
    while(counter()<until)asm volatile("yield");
#endif
}
