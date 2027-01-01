/* SPDX-License-Identifier: MPL-2.0 */
#include "link.h"
static struct DirectNet *const net=(void*)LINK_PA;
static unsigned net_out,net_in,net_drop;
#ifdef D22
#include "../d24/clock.h"
static struct ClockLog clocks;
static unsigned gap_us, rx_peak, tx_peak, rx_overrun, rx_unavailable, tx_busy;
static void net_sample(uint64_t now){
    static uint64_t last,check;
    if(!__atomic_load_n(&net->enabled,__ATOMIC_ACQUIRE)){
        last=check=0;return;
    }
    if(!last)wr32le(GEM_BASE+RSR,5);
    if(last && now-last>gap_us*(GET(cntfrq_el0)/1000000))
        gap_us=(now-last)*1000000/GET(cntfrq_el0);
    last=now;
    if(now<check)return;
    check=now+GET(cntfrq_el0)/100;
    unsigned flags=rd32le(GEM_BASE+RSR)&5;
    if(flags){
        rx_overrun+=!!(flags&4);rx_unavailable+=flags&1;
        wr32le(GEM_BASE+RSR,flags);
    }
}
#endif
#ifndef CM4_RUN
static unsigned property(unsigned tag,unsigned id,int second,unsigned rate){
    static volatile unsigned m[9] __attribute__((section(".dma"),aligned(64)));
    static bool failed;
    if(failed)return 0;
    volatile unsigned *mb=(void*)0x107c013880ull;
    unsigned token=(unsigned)(uintptr_t)m|0xc0000008u;
    m[0]=rate?36:32;m[1]=0;m[2]=tag;m[3]=rate?12:8;m[4]=0;m[5]=id;m[6]=rate;m[7]=m[8]=0;
    fence();
    uint64_t end=counter()+GET(cntfrq_el0)/12;
    while(mb[14]>>31)if(counter()>end){failed=true;return 0;}
    mb[8]=token;
    while(counter()<end){
        if((mb[6]&0x40000000)||mb[0]!=token)continue;
        fence();
        return m[1]==0x80000000 && (m[4]>>31)?m[5+second]:0;
    }
    failed=true;
    return 0;
}
static unsigned prop(unsigned tag,unsigned id,int second){
    return property(tag,id,second,0);
}
static void sensor_tick(uint64_t now){
    static uint64_t next;
    static unsigned samples;
    if(now<next)return;
    next=now+GET(cntfrq_el0)/2;
    unsigned sample=IO(0x107d542200ull);
    int mc=450000-550*(int)(sample&1023);
    unsigned values[]={0,0,(sample&65536)&&mc>0?(unsigned)mc:0,prop(0x30046,0,0),
        prop(0x30002,3,1),prop(0x30047,3,1),prop(0x30003,1,1),prop(0x10002,0,0)};
#if defined(D19) && !defined(CORE_2711)
    p1_fan(values[2]);
#endif
    for(unsigned i=2;i<8;i++)__atomic_store_n(&net->mon[i],__builtin_bswap32(values[i]),__ATOMIC_RELEASE);
#ifdef D22
    clock_add(&clocks,values[5],values[3],values[2]);
#endif
    samples++;
    __atomic_store_n(&net->mon[1],__builtin_bswap32(samples),__ATOMIC_RELEASE);
}
#endif
#ifdef DIRECT_WIFI
#include "../../../Hardware/wifi/service.h"
static struct RadioService wlan;
static struct SDIO *station;
static uint8_t radio_mac[6];
static bool deliver(const uint8_t *,unsigned);
static void radio_poll(void){
    static uint64_t next;
    static uint8_t rxbuf[FRAME_SIZE];
    if(!wlan.sdio)return;
    uint64_t now=counter(),hz=GET(cntfrq_el0);
    if(now<next && !__atomic_load_n(&net->radio.command,__ATOMIC_ACQUIRE)
       && !(mode && wlan.via_radio))return;
    next=now+hz/1000;
    radio_step(&wlan,!!mode,(uint32_t)(now/hz*1000+now%hz*1000/hz));
    for(unsigned i=0;i<8;i++){
        unsigned n=radio_receive(&wlan,rxbuf);
        if(!n)break;
        deliver(rxbuf,n);
    }
}
static bool station_send(const uint8_t *data,unsigned len){
    if(mode)return gem_send(data,len);
    return radio_send(&wlan,data,len);
}
#else
#define station_send gem_send
#endif
static void net_on(void){
#ifdef DIRECT_WIFI
    if(station){
        if(!same6(mac,radio_mac))report("WIFI E8 MAC MISMATCH");
        else report(radio_attach(&wlan,&net->radio,station)?"WIFI APWF OK":"WIFI E9 ATTACH");
    }
#endif
    copy6(net->mac,mac);
    __atomic_store_n(&net->ready,1,__ATOMIC_RELEASE);
}
static void net_poll(void){
#ifdef DIRECT_WIFI
    radio_poll();
    __atomic_store_n(&net->link,!!mode || wlan.via_radio,__ATOMIC_RELEASE);
#else
    __atomic_store_n(&net->link,!!mode,__ATOMIC_RELEASE);
#endif
    struct Frame *f=peek_frame(&net->tx);
    if(!f)return;
    unsigned n=frame_size(f);
#ifdef D22
    unsigned depth=(uint8_t)(__atomic_load_n(&net->tx.head,__ATOMIC_ACQUIRE)-net->tx.tail);
    if(depth>tx_peak)tx_peak=depth;
    if(!station_send(f->data,n)){tx_busy++;return;}
#else
    if(!station_send(f->data,n))return;
#endif
    if(n>=34 && f->data[12]==8 && f->data[13]==0 && f->data[26] && f->data[26]<224){
        ip=be(f->data+26);
        __atomic_store_n(&net->has_ip,1,__ATOMIC_RELEASE);
    }
    release_frame(&net->tx);net_out++;
}
static bool deliver(const uint8_t *p,unsigned n){
    if(n<14 || n>FRAME_SIZE || !__atomic_load_n(&net->enabled,__ATOMIC_ACQUIRE))return false;
    if(n>=43 && u16(p+12)==0x800 && p[14]==0x45 && p[23]==17 &&
       u16(p+36)==6868 && be(p+30)==ip && be(p+26)==PEER)return false;
    struct Frame *f=reserve_frame(&net->rx);
    if(!f){net_drop++;return true;}
    for(unsigned j=0;j<n;j++)f->data[j]=p[j];
    commit_frame(&net->rx,n);net_in++;
#ifdef D22
    unsigned depth=(uint8_t)(net->rx.head-__atomic_load_n(&net->rx.tail,__ATOMIC_ACQUIRE));
    if(depth>rx_peak)rx_peak=depth;
#endif
    return true;
}
#ifdef D22
/* Same mailbox sequence as bcm2712_v3d_init in the project's MPL fork. */
void gpu_clock(void){
    static volatile unsigned m[16] __attribute__((section(".dma"),aligned(64)));
    volatile unsigned *mb=(void*)0x107c013880ull;
    unsigned token=(unsigned)(uintptr_t)m|0xc0000008u;
    unsigned arm=target_hz(prop(0x30004,3,1));
    if(arm && property(0x38002,3,1,arm)){
        bcm2712_udelay(1000);
        report(prop(0x30002,3,1)==arm?"ARM CLOCK SET":"ARM CLOCK LIMITED");
    }else report("ARM CLOCK DEFAULT");
    unsigned max=prop(0x30004,5,1);
    if(!max){report("GPU CLOCK QUERY FAIL");return;}
    for(unsigned i=0;i<2;i++){
        m[0]=32+4*i;m[1]=0;m[2]=0x38001+i;m[3]=m[4]=8+4*i;
        m[5]=5;m[6]=i?max:1;m[7]=m[8]=0;
        fence();
        uint64_t end=counter()+GET(cntfrq_el0)/8;
        while(mb[14]>>31)if(counter()>end)return;
        mb[8]=token;
        while((mb[6]&0x40000000)||mb[0]!=token)if(counter()>end)return;
        fence();
        if(m[1]!=0x80000000)return;
    }
    bcm2712_udelay(100);
    unsigned pm=IO(0x107d200304ull);
    if(!(pm&64)){IO(0x107d200304ull)=0x5a000040|pm;fence();bcm2712_udelay(50);}
    if(!(IO(0x107d200304ull)&64))return;
    IO(0x6820106c)=1;
    report("V3D CLOCK ON");
}
#endif
