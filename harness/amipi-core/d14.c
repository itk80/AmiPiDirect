/* SPDX-License-Identifier: MPL-2.0
 * Standalone LE EL1. D142 enables network DMA. D14_BUS opts into FPGA access. No guest or SD.
 * The same raw file runs on virt with a RAM surface in place of VideoCore. */
#include "platform.h"
#include "pi5_mailbox.h"
#if defined(CM5_DATA) || (defined(CM4_DM) && defined(CM4_RW) && !defined(CM4_MODEL))
#define FW_REQUEST (*(volatile uint32_t*)0x68e00010ul)
/* CPU0 serialises mailbox calls. SET_REBOOT_FLAGS requests tryboot.txt
 * for one warm boot. A cold boot keeps config.txt. Never reset here. */
static volatile uint32_t fw_message[8] __attribute__((section(".dma"),aligned(64)));
static uint64_t fw_freq(void){uint64_t v;asm volatile("mrs %0,cntfrq_el0":"=r"(v));return v;}
static void fw_poll(void){
    if(FW_REQUEST!=1)return;
    volatile uint32_t *mb=(void*)MAILBOX_PA;
    const unsigned req[]={32,0,0x38064,4,4,1,0,0};
    unsigned token=(unsigned)(uintptr_t)fw_message|0xc0000008u;
    uint64_t end=counter()+fw_freq()/3;
    for(unsigned i=0;i<8;i++)fw_message[i]=req[i];
    asm volatile("dsb sy":::"memory");
    while(mb[14]>>31)if(counter()>end)goto fail;
    mb[8]=token;
    while((mb[6]&0x40000000)||mb[0]!=token)if(counter()>end)goto fail;
    asm volatile("dsb sy":::"memory");
    if(fw_message[1]==0x80000000 && (fw_message[4]>>31)){FW_REQUEST=2;return;}
fail:
    FW_REQUEST=3;
}
static void publish_fw_id(void){
    FW_REQUEST=0;
    static const char id[16]="APDFW-ID-UNSET!!";
    const volatile char *s=id;
    for(unsigned i=0;i<16;i++)((volatile char*)0x68e00000ul)[i]=s[i];
}
#endif
#ifdef D20
#include "memory.h"
#endif
#define GET(r) ({uint64_t x;asm volatile("mrs %0," #r:"=r"(x));x;})
#define SET(r,x) asm volatile("msr " #r ",%0"::"r"((uint64_t)(x)):"memory")
#define IO(a) (*(volatile uint32_t*)(uintptr_t)(a))
uint64_t l1[512] __attribute__((aligned(4096)));
static struct Pi5Screen screen;
static uintptr_t uart;
#ifdef BOOT_VERSION
#if defined(CM5_HVS) && defined(DIRECT_W4) && defined(D30)
#define UI_AUDIO_SERVICE
extern void service30(void);
#endif
#include "bootui/stream.h"
static struct BootDisplay splash;
static struct BootStream stream;
static unsigned boot_ready;
/* CPU0 continues reporting peripheral startup while CPU2 owns HDMI. */
static char pending_log[16][80];
static unsigned published_log,read_log;
static void boot_handoff(void){
    if(splash.base)ui_progress(&splash,4,0);
    screen.base=0;
    __atomic_store_n(&boot_ready,1,__ATOMIC_RELEASE);
}
void boot_poll(void){
    if(!__atomic_load_n(&boot_ready,__ATOMIC_ACQUIRE))return;
#ifdef UI_AUDIO_SERVICE
    /* Only CPU2 owns the PCM engine, after the display handoff. */
    splash.service=service30;
#endif
    if(read_log<__atomic_load_n(&published_log,__ATOMIC_ACQUIRE)){
        ui_report(&splash,pending_log[read_log++]);
        return;
    }
    unsigned n=__builtin_bswap32(__atomic_load_n((volatile unsigned*)0x68210000,__ATOMIC_ACQUIRE));
    ui_serial(&splash,&stream,(const volatile uint8_t*)0x68210004,n);
}
#else
static unsigned line;
#endif
#ifdef D142
#include <stdbool.h>
#ifdef CORE_2711
static uint8_t mac[6],journal[2048]; /* with the board facts, read over UDP */
#else
static uint8_t mac[6],journal[1024];
#endif
static unsigned logged;
#endif
#ifdef D52
static uint64_t boot_tick;
static uint32_t stamps[64], nstamps;
static unsigned boot_ms(void){
    return (unsigned)((GET(cntpct_el0)-boot_tick)*1000/GET(cntfrq_el0));
}
#define EL1_BANNER "AMIPI D52 EL1"
#else
#define EL1_BANNER "AMIPI D14 EL1"
#endif

#include "d14_fdt.h"
#ifdef DIRECT_WIFI
static const uint8_t *wifi_dtb;
#ifndef CM4_MODEL
static void wifi_early(void);
#endif
#endif
static void serial(const char *s){
    for(;*s;s++){
        unsigned limit=100000;
        while(IO(uart+24)&32)if(!--limit)return;
        IO(uart)=*s;
    }
}
#ifndef BOOT_VERSION
/* 3 by 5 glyphs, left to right, top to bottom. */
static unsigned glyph(char c){
    switch(c){
#if defined(D142) || defined(CORE_2711)
#if defined(D14_BUS) || defined(CORE_2711)
    case 'B':return 0x6bae;case 'Y':return 0x5a92;case 'W':return 0x5bfd;
#endif
    case '0':return 0x7b6f;case '2':return 0x73e7;case '3':return 0x73cf;
    case '5':return 0x79cf;case '6':return 0x79ef;case '7':return 0x7249;
    case '8':return 0x7bef;case '9':return 0x7bcf;case '.':return 2;
    case 'G':return 0x796f;case 'N':return 0x5ffd;case 'V':return 0x5b6a;
#endif
    case 'A':return 0x2bed;case 'C':return 0x7927;case 'D':return 0x6b6e;
    case 'E':return 0x79a7;case 'F':return 0x79a4;case 'H':return 0x5bed;
    case 'I':return 0x7497;case 'K':return 0x5bad;case 'L':return 0x4927;
    case 'M':return 0x5fed;case 'O':return 0x7b6f;case 'P':return 0x7be4;
    case 'R':return 0x6bad;case 'S':return 0x79cf;case 'T':return 0x7492;
    case 'U':return 0x5b6f;case '1':return 0x2c97;case '4':return 0x5bc9;
    default:return 0;
    }
}
#endif
static void report(const char *s){
#ifdef D142
#ifdef D52
    if(logged<sizeof journal && nstamps<64)stamps[nstamps++]=boot_ms();
#endif
    for(const char *p=s;*p && logged<sizeof journal;p++)journal[logged++]=*p;
    if(logged<sizeof journal)journal[logged++]='\n';
#endif
    serial(s);serial("\r\n");
#ifdef BOOT_VERSION
    if(!screen.base){
        unsigned i=__atomic_load_n(&published_log,__ATOMIC_RELAXED);
        if(boot_ready && i<16){
            unsigned j=0;
            while(s[j] && j<79){pending_log[i][j]=s[j];j++;}
            pending_log[i][j]=0;
            __atomic_store_n(&published_log,i+1,__ATOMIC_RELEASE);
        }
        return;
    }
    ui_report(&splash,s);
#else
    if(!screen.base)return;
#ifdef D14_BUS
    unsigned scale=screen.height/175;
    if(scale>screen.width/104)scale=screen.width/104;
#elif defined(CORE_2711)
    unsigned scale=screen.height/220; /* 34 lines or more at 480, 720 and 1080 */
#elif defined(D142)
    unsigned scale=screen.height/90;
    if(scale>screen.width/88)scale=screen.width/88;
#else
    unsigned scale=screen.width>=1280?12:6;
#endif
    for(unsigned i=0;s[i];i++){
        unsigned g=glyph(s[i]);
        for(unsigned y=0;y<5*scale;y++)for(unsigned x=0;x<3*scale;x++){
            unsigned bit=14-y/scale*3-x/scale;
            if(!(g&(1u<<bit)))continue;
            unsigned px=scale*(2+i*4)+x,py=scale*(2+line*7)+y;
            if(px>=screen.width || py>=screen.height)continue;
            volatile uint8_t *p=screen.base+py*screen.pitch+px*screen.bytes;
            if(screen.bytes==4)*(volatile uint32_t*)p=~0u;
            else *(volatile uint16_t*)p=0xffff;
        }
    }
    line++;
#endif
    asm volatile("dsb sy":::"memory");
}
#ifdef CORE_2711
/* What the next stages need to know about a board: a tag and a hex value. */
static void value(const char *tag,uint64_t v){
    char s[24];
    unsigned n=0;
    while(*tag)s[n++]=*tag++;
    s[n++]=' ';
    for(int i=v>>32?36:28;i>=0;i-=4)s[n++]="0123456789ABCDEF"[v>>i&15];
    s[n]=0;
    report(s);
}
static uint64_t cells(const uint8_t *p,unsigned n){
    uint64_t v=0;
    while(n--){v=v<<32|be(p);p+=4;}
    return v;
}
/* Where the start code put the tree, what it reserves and where RAM is:
   the memory map of the next stage is checked against these. */
static void board_facts(const uint8_t *p){
    value("DTB",(uintptr_t)p);
    unsigned st=be(p+8),str=be(p+12),res=be(p+16),end=st+be(p+36);
    unsigned ac=2,sc=1,depth=0,kind=0,shown[3]={0,0,0};
    unsigned len=be(p+4),names=be(p+32);
    if(res<40 || (res&7))return;
    for(unsigned i=0;i<4 && res<=len-16;i++,res+=16){
        uint64_t a=cells(p+res,2),n=cells(p+res+8,2);
        if(!a && !n)break;
        value("RES",a);value("LEN",n);
    }
    for(unsigned i=st;i+8<=end;){
        unsigned op=be(p+i);i+=4;
        if(op==1){
            if(++depth==2){
                unsigned k=0,r=0;
                while(k<6 && i+k<end && p[i+k]=="memory"[k])k++;
                while(r<15 && i+r<end && p[i+r]=="reserved-memory"[r])r++;
                kind=k==6?1:r==15?2:0;
            }
            while(i<end && p[i])i++;
            i=(i+4)&~3u;
        }else if(op==2){
            if(!depth--)return;
            if(depth<2)kind=0;
        }else if(op==3){
            if(end-i<8)return;
            unsigned n=be(p+i),key=be(p+i+4);i+=8;
            if(n>end-i || key>=names)return;
            const uint8_t *name=p+str+key;
            if(depth==1 && n==4 && eq(name,names-key,"#address-cells"))ac=be(p+i);
            if(depth==1 && n==4 && eq(name,names-key,"#size-cells"))sc=be(p+i);
            /* Children of reserved-memory use the root's cells on these boards. */
            if(kind && depth==kind+1 && ac && ac<3 && sc && sc<3 && eq(name,names-key,"reg"))
                for(unsigned j=0;j+4*(ac+sc)<=n && shown[kind]<4;j+=4*(ac+sc)){
                    uint64_t size=cells(p+i+j+4*ac,sc);
                    if(!size)continue; /* a place the start code did not fill */
                    value(kind==1?"RAM":"RSV",cells(p+i+j,ac));
                    value("LEN",size);
                    shown[kind]++;
                }
            i+=(n+3)&~3u;
        }else if(op!=4)return;
    }
}
#endif
#if defined(CORE_2711) && defined(D142)
/* A controller the tree does not name may not be there: reading it would end in a silent stop. */
static bool in_tree(const uint8_t *p,const char *s){
    unsigned n=0,len=be(p+4);
    while(s[n])n++;
    for(unsigned i=0;i+n<=len;i++){
        unsigned k=0;
        while(k<n && p[i+k]==(uint8_t)s[k])k++;
        if(k==n)return true;
    }
    return false;
}
#endif
#ifdef C2_SMP
#include "c2/smp.inc"
#endif
#ifdef CM4_SD_PROBE
#include "c2/boot.inc"
#endif
static int identity(uintptr_t base){
    /* 39-bit VA, 40-bit PA, 4 KiB granule. Normal non-cacheable RAM,
       device nGnRE peripherals. Leave caches disabled for firmware DMA. */
    const uint64_t device=(3ull<<53)|0x405;
#ifdef D142
    if(!base)l1[124]=0x1f00000000ull|device;
#endif
#ifdef N1
    if(!base)l1[108]=0x1b00000000ull|device;
#endif
    if(base){l1[0]=device;l1[1]=base|0x701;}
#ifdef CORE_2711
    else {l1[0]=0x701;
#ifdef C2_SMP
        l1[1]=0x40000701;
#endif
#if defined(CM4_NVME) || defined(CM4_NVBOOT) || defined(PI4_VL805)
        l1[24]=0x600000000ull|device;
#endif
        l1[3]=0xc0000000ull|device;}
#else
    else {l1[0]=0x701;l1[64]=0x1000000000ull|device;l1[65]=0x1040000000ull|device;}
#endif
#if defined(D15) || defined(CM4_RUN)
    if(!base){
        /* CPU code, SHA state and stack WB. Keep GEM, VC and scanout uncached. */
        static uint64_t low[512] __attribute__((aligned(4096)));
        for(unsigned i=0;i<512;i++)low[i]=(i<<21)|0x701;
        low[0]=0x709;
#ifdef D20
        for(unsigned i=LOW_START>>21;i<480;i++)low[i]=(i<<21)|0x709;
#endif
        l1[0]=(uintptr_t)low|3;
        l1[1]=0x40000709ull;
    }
    SET(mair_el1,0xff0444);
#else
    SET(mair_el1,0x0444);
#endif
    SET(ttbr0_el1,(uintptr_t)l1);
    SET(tcr_el1,0x200803519ull);
    asm volatile("dsb sy; isb; tlbi vmalle1; dsb sy; isb":::"memory");
#if defined(D15) || defined(CM4_RUN)
    SET(sctlr_el1,GET(sctlr_el1)|0x1005);
#else
    SET(sctlr_el1,GET(sctlr_el1)|1);
#endif
    asm volatile("isb; at s1e1r,%0; isb"::"r"((uintptr_t)l1):"memory");
    return (GET(par_el1)&0xffffffffff001ull)==(uintptr_t)l1;
}
#ifdef D142
#include "net/hardware.inc"
#ifdef N1
#include "nvme/cm5.inc"
#endif
#include "net/virtio.inc"
#ifdef D15
static void w32(uint8_t *,unsigned);
#include "d15/load.inc"
#endif
#include "net/console.inc"
#if defined(DIRECT_WIFI) && !defined(CM4_MODEL)
#include "net/radio.inc"
#endif
#endif
#ifdef CORE_2711
void diagnostic(uintptr_t dtb,uintptr_t base,unsigned entry,unsigned actlr){
#else
void diagnostic(uintptr_t dtb,uintptr_t base){
#endif
    if(GET(CurrentEL)!=4 || dtb<base+0x100000 || dtb>base+0x3fe00000 || (dtb&7))return;
#if defined(D15) || (defined(D142) && defined(CORE_2711))
    if(!base && dtb<0x400000)return; /* the pool of the network starts at 2 MiB */
#endif
#ifdef DIRECT_WIFI
    if(!base)wifi_dtb=(const uint8_t*)dtb;
#endif
    if(!compatible((const uint8_t*)dtb,0x200000,base?"linux,dummy-virt":SOC_NAME))return;
    uart=base?0x09000000:UART_PA;
#ifdef D52
    boot_tick=GET(cntpct_el0);
    if(!GET(cntfrq_el0))return;
#endif
    report(EL1_BANNER);
    uint64_t hz=GET(cntfrq_el0);
    if(hz<1000 || hz>1000000000)return;
    if(base){
        screen.width=640;screen.height=400;screen.pitch=2560;screen.bytes=4;
        screen.base=(void*)0x42000000;
    }else{
        uintptr_t pa=request(&screen);
        if(!pa){
            report("HDMI FAIL");
#ifndef D142
            return;
#endif
        }
        screen.base=(void*)pa;
    }
#ifdef D142
    if(screen.base)
#endif
#ifdef BOOT_VERSION
    ui_start(&splash,screen.base,screen.width,screen.height,screen.pitch,screen.bytes);
#else
    for(unsigned y=0;y<screen.height;y++)
        for(unsigned i=0;i<screen.pitch;i+=4)
            IO(screen.base+y*screen.pitch+i)=0;
#endif
    report(EL1_BANNER);
#ifdef CORE_2711
    value("EL",entry>>2);
    value("MIDR",GET(midr_el1));
    value("CPU",GET(mpidr_el1));
    value("ACT",actlr); /* as read back in EL2; EL1 may not read it */
    value("FB",msg[19]);
    value("FB E",msg[19]+msg[20]);
    value("FB STATUS",msg[1]);
    value("WIDTH",msg[5]); value("HEIGHT",msg[6]);
    value("DEPTH",msg[15]); value("PITCH",msg[24]);
    board_facts((const uint8_t*)dtb);
#endif
#ifdef D142
    if(screen.base)
#endif
    report(base?"RAM OK":"HDMI OK");
    if(!identity(base)){report("MMU FAIL");return;}
    report("MMU OK");
    /* Poll ISTATUS with interrupts masked. Does not assume GIC routing. */
    SET(cntp_tval_el0,hz/1000);
    SET(cntp_ctl_el0,3);
    asm volatile("isb");
    unsigned limit=10000000;
    while(!(GET(cntp_ctl_el0)&4) && --limit){}
    SET(cntp_ctl_el0,0);
    if(!limit){report("TIMER FAIL");return;}
    report("TIMER OK");
#ifdef D142
#ifndef CORE_2711
    if(!base && compatible((const uint8_t*)dtb,0x200000,"raspberrypi,5-compute-module")){
        phy_addr=0;
        report("CM5 PHY 0");
    }
#endif
#ifdef CM4_RUN
#ifdef CM4_MODEL
    run4((const uint8_t*)0x300000);
    for(;;)service4();
#else
    if(!base)run4((const uint8_t*)dtb);
#endif
#elif defined(CM4_SD_PROBE)
    if(!base)probe2711((const uint8_t *)dtb);
#endif
    report(D14_VERSION " NET");
#ifdef D15
#if defined(DIRECT_CARD) && !defined(CORE_2711) && !defined(N5)
    /* Identify the board before MDIO can change the PHY address. */
    if(!base){
        const uint8_t *tree=(const uint8_t*)dtb;
        pi5b=compatible(tree,0x200000,"raspberrypi,5-model-b");
        if(pi5b)report("P1 PI5B SD PHY 1");
        if(pi5b || compatible(tree,0x200000,"raspberrypi,5-compute-module"))
            prepare_direct(dtb);
        else report("BOARD FAIL");
    }
#else
    if(!base && !phy_addr)prepare_direct(dtb);
#endif
#endif
#ifdef CORE_2711
    if(!base && !in_tree((const uint8_t*)dtb,"brcm,bcm2711-genet-v5")){report("NO GENET");return;}
#endif
    serve_net(base!=0);
#ifdef CM4_RUN
    while(live4){service4();io4_poll();}
#endif
#ifdef D16
    while(started)pad_poll(counter());
#endif
#else
#ifdef C2_SMP
#ifdef C2_QEMU_DTB
    /* QEMU replaces /memory with its low bank. Test-only second DTB. */
    report("TEST DTB");
    dtb=C2_QEMU_DTB;
#endif
    if(!start_2711((const uint8_t*)dtb)){report("SMP FAIL");return;}
#endif
    report("D14 PASS");
#endif
}
#if defined(D14_BUS) || defined(CM4_RUN)
void *memset(void *dst,int c,__SIZE_TYPE__ n){
    volatile unsigned char *p=dst;
    while(n--)*p++=c;
    return dst;
}
#endif
#if defined(DIRECT_HID) || defined(CM4_RUN)
void *memcpy(void *dst,const void *src,__SIZE_TYPE__ n){
    volatile unsigned char *p=dst;
    const unsigned char *s=src;
    while(n--)*p++=*s++;
    return dst;
}
#endif
