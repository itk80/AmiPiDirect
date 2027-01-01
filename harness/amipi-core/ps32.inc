/* SPDX-License-Identifier: MPL-2.0
 * D14 private, cold boot only. GPIO, PIO and DMA sequence adapted from
 * emu68-pi5 574d08af src/pistorm/ps_bcm2712_{efinix,protocol}.c and
 * src/bcm2712/support_bcm2712.c. The FPGA payload is a separate build input.
 * Included by rp1.c to share its mailbox encoder and tagged response reader. */
#include "bus.h"
#include "rp_regs.h"
extern const uint8_t ps_data[PS32_SIZE] __attribute__((visibility("hidden")));
enum { RIO=0xe0008, SET=0xe2000, CLR=0xe3000, GPIO=0xd0004, PAD=0xf0004,
       TX=0x178000, EN=0x188018, SPLIT=32, RESET_FPGA=192, ALL=0xfffffff };
#ifdef D16
__attribute__((section(".dma")))
#endif
static volatile uint32_t rxring[RP_WORDS] __attribute__((aligned(16384)));
static struct rp_link ps;
static bool simulated,claimed,pins,dma,requested;
static uint64_t freq;
static void (*logline)(const char *);
#include "ps32_model.inc"

static uint64_t now_ticks(void){
    uint64_t t;
    asm volatile("isb; mrs %0,cntvct_el0":"=r"(t));
    return t;
}
static void pause_us(unsigned us){
    if(simulated)return;
    uint64_t t=now_ticks(),duration=(freq*us+999999)/1000000;
    while(now_ticks()-t<duration){}
}
static unsigned reg_read(void *ctx,unsigned addr){
    (void)ctx;
    if(simulated)return model_read(addr);
    unsigned val=*(volatile unsigned *)(0x1f00000000ull+addr);
    asm volatile("dsb sy":::"memory");
    return val;
}
static void reg_write(void *ctx,unsigned addr,unsigned val){
    (void)ctx;
    if(simulated){model_write(addr,val);return;}
    *(volatile unsigned *)(0x1f00000000ull+addr)=val;
    asm volatile("dsb sy":::"memory");
}
static struct rp_regs regs;
static void putreg(unsigned a,unsigned v){reg_write(0,a,v);}
static unsigned getreg(unsigned a){return reg_read(0,a);}
static bool mail(void *ctx,uint8_t *p,unsigned n){
    (void)ctx;
    return rp_mailbox(&regs,p,n);
}
static void rio_pin(unsigned i,unsigned pull){
    putreg(PAD+4*i,0x63|pull);
    putreg(GPIO+8*i,5);
}
static void isolate(void){
    putreg(CLR,SPLIT);
    putreg(CLR+4,ALL^SPLIT);
    putreg(SET+4,SPLIT);
    for(unsigned i=0;i<28;i++)rio_pin(i,i==5?4:8);
    pause_us(20);
}
static void pulse_fpga(void){
    putreg(CLR,RESET_FPGA);
    putreg(SET+4,RESET_FPGA);
    pause_us(50000);
    putreg(SET,RESET_FPGA);
    pause_us(5000);
}
static int spi_begin(void){
    struct rp_link *l=&ps;
    if((getreg(EN)&2) || !discover_pio(l) || !CALL(4,2,15))return 0;
    claimed=true;
    if(!CALL(14,4,15) || !pio(l,3,0,0,0))return 0;
    pins=true;
    isolate();
    pulse_fpga();
    pause_us(10000);
    if((getreg(RIO)&0x1420000)!=0x420000){logline("STRAP FAIL");return 0;}
    unsigned high=RESET_FPGA|(1<<14)|(1<<15)|(1<<17)|(1<<18)|(1<<27);
    putreg(CLR,1<<24);
    putreg(SET,high);
    putreg(SET+4,high|(1<<24));
    pulse_fpga();
    pause_us(5000);
    unsigned spi[17]={3,0x630180a0,0x13e1};
    return pio(l,1,68,spi,0)
        && CALL(21,2,10) && CALL(22,4,10|(7<<16))
        && CALL(21,2,22) && CALL(22,4,22|(7<<16))
        && CALL(12,12,0,0,0x400400) && CALL(13,12,0,0x400400,0x400400)
        && CALL(7,20,0,0x10000,0x2000,0x40000000,0x2010580a)
        && CALL(10,2,0) && CALL(14,4,0x10001);
}
static int spi_word(uint32_t w){
    putreg(TX,w);
    if(!simulated){
        uint64_t t=now_ticks();
        while(now_ticks()-t<(freq+749999)/750000){}
    }
    return 1;
}
static int spi_finish(void){
    struct rp_link *l=&ps;
    pause_us(25);
    if(!CALL(14,4,1))return 0;
    isolate();
    return pio(l,3,0,0,0);
}
static void spi_abort(void){if(pins)putreg(CLR,SPLIT);}
static bool ready(unsigned mask){
    uint64_t start=now_ticks();
    do {
        unsigned in=getreg(RIO);
        if((in&mask)==mask)return true;
    }while(!simulated && now_ticks()-start<freq/200);
    return false;
}
static bool stop_link(void){
    struct rp_link *l=&ps;
    bool ok=true;
    if(requested){
        if(ready(1<<27)){putreg(TX,0x30000021);pause_us(50);}
        else ok=false;
        requested=false;
    }
    if(pins){putreg(CLR,SPLIT);pause_us(10);}
    if(claimed && !CALL(14,4,15))ok=false;
    if(dma){
        if(!CALL(20,8,1,0))ok=false;
        putreg(EN,0x2020000);pause_us(5);
        putreg(EN,0x200);pause_us(5);
        putreg(EN,0x2000000);
        if(getreg(EN)&2)ok=false;
        else dma=false;
    }
    if(pins)isolate();
    return ok;
}
static bool stage_ps(void *ctx,enum rp_stage s){
    (void)ctx;
    switch(s){
    case HOLD:case IDENTIFY:case PROGRAM:return claimed && pins;
    case ARM_RX:
        if(getreg(EN)&2)return false;
        putreg(GPIO+8*3,7);
        putreg(GPIO+8*6,7);
        dma=true;
        return rp_dma_arm(&regs,(uintptr_t)rxring);
    case RELEASE:
        pause_us(10);putreg(SET,SPLIT);pause_us(20);return true;
#ifdef D16
    case FENCE:pause_us(5);return true;
#endif
    case QUIESCE:return stop_link();
    default:return false;
    }
}
#ifdef D35
#ifdef D39
#include "d39/quad.h"
#include "d39/port.h"
#ifdef D40
#include "d40/video.h"
#endif
#else
#include "d35/stereo.h"
#endif
#ifdef D38
#include "d38/video.h"
#endif
#endif
#ifdef DIRECT_W4
static inline bool play_joy_read(unsigned word,bool model){
    return !model && (word&0xf0ffffff)==0xc0dff00c;
}
#endif
static bool send_ps(void *ctx,const unsigned *words,unsigned count){
    (void)ctx;
#ifdef D16
    if(count==2 && !simulated && dma && requested && ps.active &&
       (
#ifdef D39
#ifdef D40
#ifdef D41
        ((words[0]&0xffe00001)==0x01000000 && words[1]<=65535) ||
#endif
        ((words[0]>>24)==1 && video40(words[0]&0xffffff,words[1])) ||
#endif
        ((words[0]>>24)==1 && ram39(words[0]&0xffffff) && words[1]<=65535) ||
        ((words[0]>>24)==0 && ata39write(words[0],words[1])) ||
#endif
        (words[0]==0xbfee01 && !(words[1]&~255u))
#ifdef D35
        #ifdef D38
        || ((words[0]>>24)==1 && allow38(words[0]&0xffffff,words[1]))
#endif
        || ((words[0]>>24)==1 && allow35(words[0]&0xffffff,words[1]))
#endif
       ) && ready((1<<27)|(1<<26))){
        putreg(TX,words[0]);putreg(TX,words[1]);return true;
    }
#endif
    if(count!=1 || !dma)return false;
    unsigned w=*words;
    if((w&~15u)!=0x30010000){
#if D14_BUS == 4
        if(!requested || !ps.active || !(getreg(RIO)&(1<<26)))return false;
        #ifdef D35
        unsigned addr=w&0xffffff;
#ifdef D39
        if(!simulated && (((w>>28)==12&&(ram39(addr)||addr==ATA39))||
            ((w>>28)==1&&(addr==ATA39+28||addr==0xda9000||addr==0xdaa000)))){
            if(!ready(1<<27))return false;
            putreg(TX,w);return true;
        }
#endif
        if(!simulated && (w>>28)==12 && (
#ifdef D38
           ram38(addr)||(addr>=0xdff180&&addr<=0xdff1be&&!(addr&1))||
#endif
#ifdef D40
#ifdef D41
           (!(addr&1)&&addr<0x200000)||
#endif
           ram40(addr)||addr==0xdff006||
#endif
           ram35(addr)||addr==0xdff002||
           addr==0xdff01c||addr==0xdff01e)){
            if(!ready(1<<27))return false;
            putreg(TX,w);return true;
        }
#endif
        switch(w&0xf0ffffff){
        case 0xc0dff004:case 0xc0dff006:case 0xc0dff07c:case 0x10bfe001:break;
#ifdef D16
        case 0xc0dff00a:case 0xc0dff016:case 0x10bfed01:case 0x10bfec01:case 0x10bfee01:
            if(simulated)return false;
            break;
#endif
        default:
#if defined(D16) && defined(DIRECT_W4)
            if(play_joy_read(w,simulated))break;
#endif
            return false;
        }
#else
        return false;
#endif
    }
    if(!ready(1<<27))return false;
    putreg(TX,w);
    return true;
}
static bool poll_ps(void *ctx,unsigned next){
    (void)ctx;
    uint64_t start=now_ticks();
    do {
        if(rxring[(next+RP_WORDS-1)%RP_WORDS])return true;
    }while(!simulated && now_ticks()-start<freq/200);
    return false;
}
static void value_log(const char *label,unsigned val,unsigned digits){
    char buf[32],*p=buf;
    while(*label)*p++=*label++;
    *p++=' ';
    while(digits)*p++="0123456789ABCDEF"[(val>>(4*--digits))&15];
    *p=0;logline(buf);
}
#if D14_BUS == 4
static bool owner(void){
    unsigned status;
    if(read_response(&ps,0x30010000,2,&status))return false;
    value_log("BM",status,8);
    return (status&0xffffe001)==0x50322001;
}
static bool chipset(void){
    if(!ready((1<<27)|(1<<26)))return false;
    requested=true;
    putreg(TX,0x30008021);
    pause_us(50);
    if(!ready(16) || !owner()){logline("BM FAIL");return false;}
    ps.active=true;
    unsigned vpos,a,b,lisa,pra;
    if(rp_cycle(&ps,0xdff004,2,false,&vpos))return false;
    value_log("VPOSR",vpos,4);
    if(!vpos || vpos==65535 || rp_cycle(&ps,0xdff006,2,false,&a))return false;
    value_log("VHPOSR",a,4);
    pause_us(1000);
    if(rp_cycle(&ps,0xdff006,2,false,&b))return false;
    value_log("VHPOSR",b,4);
    if(!((a^b)&0xff00) || rp_cycle(&ps,0xdff07c,2,false,&lisa))return false;
    value_log("LISA",lisa,4);
    if((lisa&255)!=0xf8 || rp_cycle(&ps,0xbfe001,1,false,&pra))return false;
    value_log("PRA",pra,2);
    unsigned x=getreg(RIO),y=getreg(RIO);
    value_log("IPL",y&7,1);
    return (x&y&(1<<26)) && !((x^y)&7) && owner();
}
#endif
bool ps_diagnostic(bool qemu,void (*report)(const char *)){
    simulated=qemu;logline=report;
    asm volatile("mrs %0,cntfrq_el0":"=r"(freq));
    report(qemu?"PS32 MODEL":"PS32 HW");
    regs=(struct rp_regs){0,reg_read,reg_write,100000};
    ps.io.mail=mail;
    /* Construct addresses at runtime. virt runs the same flat image +1 GiB. */
    struct sink spi;
    volatile struct sink *s=&spi;
    s->begin=spi_begin;s->put=spi_word;s->finish=spi_finish;s->abort=spi_abort;
    bool ok=configure_ps32(&spi,ps_data,PS32_SIZE)==READY;
    if(ok){
        report("SPI OK");
        struct rp_io io;
        volatile struct rp_io *v=&io;
        v->ctx=0;v->stage=stage_ps;v->mail=mail;
        v->send=send_ps;v->poll=poll_ps;v->ring=rxring;
        enum rp_error e=probe(&ps,io);
        value_log("P2",ps.status,8);
        ok=e==RP_OK;
        if(!ok){
            value_log("RP FAIL",e,1);
            value_log("SLOT",ps.failed_at,4);
        }
#if D14_BUS == 4
        if(ok)ok=chipset();
#endif
#ifdef D16
        if(ok && !qemu){report("PAD READY");return true;}
#endif
        if(dma && !ps.unsafe)rp_stop(&ps);
    }else{
        report("SPI FAIL");
        if(!stop_link())ps.unsafe=true;
    }
    report(ps.unsafe?"STOP FAIL":"STOP OK");
    ok=ok && !ps.unsafe;
#if D14_BUS == 4
    report(ok?"D14.4 PASS":"D14.4 FAIL");
#else
    report(ok?"D14.3 PASS":"D14.3 FAIL");
#endif
    return ok;
}

#ifdef D16
#include "d15/pad.inc"
#endif
