/* SPDX-License-Identifier: MPL-2.0
 * BCM2711 HDMI0. Register definitions and MAI sequence from AmiPi603
 * fork/emu68/src/raspi/hdmi_audio{_regs.h,.c}, MPL-2.0. CPU2 polling only.
 * Never take over an active MAI stream. No DMA. Borrow only the PHY audio power bit. */
#include "media.h"
#include "hdmi_audio_regs.h"
#include "../../../Hardware/Audio/hdmi_audio_signal.h"
#ifndef PCM4_TEST
static unsigned read4(unsigned off){
    unsigned v=*(volatile unsigned*)(0xfef00000ul+off);
    asm volatile("dmb oshld":::"memory");return v;
}
static void write4(unsigned off,unsigned v){
    asm volatile("dmb oshst":::"memory");
    *(volatile unsigned*)(0xfef00000ul+off)=v;
}
static uint64_t usec4(void){
    uint64_t n,h;
    asm volatile("mrs %0,cntpct_el0; mrs %1,cntfrq_el0":"=r"(n),"=r"(h));
    return n/(h/1000000);
}
#define STREAM ((struct Media4*)PLAY_PA)
#endif
static const unsigned regs4[]={HA_MAP,HA_CONFIG,HA_PACKET,HA_CRP,HA_CTS0,HA_CTS1,HA_THR,HA_FMT,HA_SMP};
enum { AUDIO_PD4=1u<<4 };
static unsigned power4,saved4[19],state4,pos4,sample4;
static uint64_t limit4;
enum {OFF4,WAIT4,RUN4,DRAIN4,STOP4,REFUSED4,FAILED4};
static void stop4(void){
    write4(HA_RAM_CFG,read4(HA_RAM_CFG)&~HA_AUDIO_BIT);
    write4(HA_CTL,(HA_RUN&~HA_ENABLE)|HA_ERRORS);
    state4=STOP4;limit4=usec4()+100000;
}
void service_pcm4(void){
    struct Media4 *m=STREAM;
    unsigned on=mget(&m->session);
    if(!on || state4>=STOP4)mput(&m->tail,mget(&m->head));
    if(state4==REFUSED4 && !on)state4=OFF4;
    if(state4>=REFUSED4)return;
    if(state4==STOP4){
        if((read4(HA_CTL)&HA_BUSY) || (read4(HA_RAM_STATUS)&HA_AUDIO_BIT)){
            if(usec4()>limit4)state4=FAILED4;
            return;
        }
        write4(HA_CTL,HA_FLUSH|HA_RESET|HA_ERRORS);
        for(unsigned i=0;i<9;i++){
            write4(regs4[i],saved4[i]);write4(HA_RAM_AUDIO+4*i,saved4[9+i]);
        }
        if(power4)write4(HA_PHY_POWER,read4(HA_PHY_POWER)|AUDIO_PD4);
        write4(HA_CTL,saved4[18]);
        state4=on?REFUSED4:OFF4;return;
    }
    if(state4==DRAIN4){
        /* Boot firmware can leave slot 4 enabled without an MAI producer.
         * Do not touch packet RAM until hardware confirms it is idle. */
        if(!on){state4=OFF4;return;}
        if(usec4()>=limit4 || (read4(HA_CTL)&(HA_ENABLE|HA_BUSY)) ||
           (read4(HA_RAM_CFG)&HA_AUDIO_BIT)){state4=REFUSED4;return;}
        if(read4(HA_RAM_STATUS)&HA_AUDIO_BIT)return;
        state4=OFF4;
    }
    if(!on){if(state4)stop4();return;}
    if(!state4 && mget(&m->head)-mget(&m->tail)<1024)return;
    unsigned cfg=read4(HA_RAM_CFG),ctl=read4(HA_CTL);
    int link=(cfg&65536) && (read4(HA_HOTPLUG)&1);
    if(!state4){
        unsigned n,cts,packet[9];
        unsigned clock=hdmiAudioPixelClock(read4(HA_RM_OFFSET),read4(HA_PHY_DIV),
            read4(HA_RM_FORMAT),read4(HA_PHY_CTL0),read4(HA_PHY_CTL1),read4(HA_PHY_PDIV));
        if(!link || (ctl&(HA_ENABLE|HA_BUSY)) ||
           !hdmiAudioAcr(clock,&n,&cts)){
            state4=REFUSED4;return;
        }
        if((cfg|read4(HA_RAM_STATUS))&HA_AUDIO_BIT){
            write4(HA_RAM_CFG,cfg&~HA_AUDIO_BIT);
            state4=DRAIN4;limit4=usec4()+100000;
            return;
        }
        hdmiAudioInfoframe(packet);
        for(unsigned i=0;i<9;i++){
            saved4[i]=read4(regs4[i]);saved4[9+i]=read4(HA_RAM_AUDIO+4*i);
        }
        saved4[18]=ctl&HA_CTL_SETTINGS;
        power4=read4(HA_PHY_POWER)&AUDIO_PD4;
        write4(HA_CTL,HA_RESET|HA_FLUSH|HA_ERRORS);
        const unsigned vals[]={16,(3u<<26)|3,0x21002003,(1u<<24)|n,cts,cts,0x10101c1c,0x20900,2250<<8};
        for(unsigned i=0;i<9;i++){
            write4(regs4[i],vals[i]);write4(HA_RAM_AUDIO+4*i,packet[i]);
        }
        write4(HA_CTL,HA_RUN&~HA_ENABLE);
        write4(HA_RAM_CFG,cfg|HA_AUDIO_BIT);
        state4=WAIT4;pos4=0;limit4=usec4()+100000;return;
    }
    if(!link || usec4()>limit4){stop4();return;}
    /* A delayed scanout can starve the FIFO. Acknowledge the latched
     * underrun without abandoning the remaining session. */
    if(ctl&HA_ERRORS){
        if(state4!=RUN4 || (ctl&HA_ERRORS&~HA_UNDERRUN)){stop4();return;}
        write4(HA_CTL,HA_RUN|(ctl&HA_UNDERRUN));
    }
    if(state4==WAIT4 && !(read4(HA_RAM_STATUS)&HA_AUDIO_BIT))return;
    for(unsigned i=0;i<32 && !(read4(HA_CTL)&HA_FULL);i++){
        if(!(pos4&1))sample4=mnext(m);
        int16_t v=pos4&1?sample4:sample4>>16;
        write4(HA_DATA,hdmiAudioSubframe(v,pos4>>1,pos4&1));
        pos4=(pos4+1)%384;
        if(!i)limit4=usec4()+100000;
    }
    if(state4==WAIT4){
        if(power4)write4(HA_PHY_POWER,read4(HA_PHY_POWER)&~AUDIO_PD4);
        write4(HA_CTL,HA_RUN);
        state4=RUN4;
    }
}
