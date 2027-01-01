/* SPDX-License-Identifier: MIT
 * PS32 GPIO strobes and Efinix sequence adapted from ps_protocol.c,
 * AmigaPPC fork/emu68 aef28b15, for PiStorm32-lite on CM4 only.
 * Copyright 2022 Claude Schwarz
 * Copyright 2022 Niklas Ekström
 * Copyright 2022-2025 Michal Schulz (Emu68 adaptations)
 * Single-slot, timed transactions. CIA-A keyboard bytes and AGA display words.
 */
#define PIN4(i) (1u<<(i))
#define OUT4(i) (1u<<(3*((i)%10)))
static volatile unsigned *const gpio4=(void*)0xfe200000;
static unsigned pins4;
static bool keyboard4;
static uint32_t bus_cycles4;
static void wait4(unsigned us){
    uint64_t end=counter()+GET(cntfrq_el0)*us/1000000;
    while(counter()<end)asm volatile("yield");
}
static void dir4(bool out){
    gpio4[0]=OUT4(6)|OUT4(7)|(out?OUT4(8)|OUT4(9):0);
    gpio4[1]=out?0x09249249:0;
    gpio4[2]=pins4|OUT4(24)|OUT4(25)|OUT4(26)|(out?0x249:0);
}
static void reg4(unsigned addr,unsigned data){
    gpio4[7]=(addr<<24)|((data&65535)<<8);
    for(int i=0;i<3;i++)gpio4[10]=PIN4(7);
    gpio4[7]=PIN4(7);
    gpio4[10]=0x07ffff00;
}
static void ctl4(unsigned data){
    dir4(true);reg4(4,data);dir4(false);
}
static bool cycle4(unsigned addr,bool word,bool write,unsigned *data){
    dir4(true);
    if(write)reg4(0,*data);
    reg4(2,addr&65535);
    reg4(3,(addr>>16)|(word?0x100:0)|(write?0:0x400));
    dir4(false);
    if(!write)for(int i=0;i<3;i++)gpio4[10]=PIN4(6);
    uint64_t end=counter()+GET(cntfrq_el0)/1000;
    while(gpio4[13]&8)if(counter()>end){
        gpio4[7]=PIN4(6);if(!word)keyboard4=false;report(word?"AGA TIMEOUT":"CIA TIMEOUT");return false;
    }
    if(!write){*data=(gpio4[13]>>8)&(word?65535:255);gpio4[7]=PIN4(6);}
    ++bus_cycles4; /* completed PS32 reads and writes only */
    return true;
}
static bool cia4(unsigned reg,bool write,unsigned *data){
    return cycle4(0xbfe001|(reg<<8),false,write,data);
}
static void start_keys4(void){
    extern const uint8_t fpga4[],fpga4_end[];
    pins4=gpio4[2]&0xff000000u; /* retain MDC/MDIO */
    gpio4[0]=OUT4(6)|OUT4(7);
    gpio4[1]=OUT4(10)|OUT4(14)|OUT4(15)|OUT4(17)|OUT4(18);
    gpio4[2]=pins4|OUT4(22)|OUT4(24)|OUT4(27);
    gpio4[7]=PIN4(6)|PIN4(7)|PIN4(14)|PIN4(15)|PIN4(18)|PIN4(17)|PIN4(22);
    gpio4[10]=PIN4(24);
    gpio4[10]=PIN4(6)|PIN4(7);wait4(50000);
    gpio4[7]=PIN4(6)|PIN4(7);wait4(1000);
    unsigned size=fpga4_end-fpga4;
    for(unsigned i=0;i<size+1000;i++){
        unsigned data=i<size?fpga4[i]:0;
        for(unsigned b=128;b;b>>=1){
            for(int j=0;j<3;j++)gpio4[10]=PIN4(22);
            gpio4[data&b?7:10]=PIN4(10);
            for(int j=0;j<4;j++)gpio4[7]=PIN4(22);
        }
        gpio4[10]=PIN4(22);
    }
    wait4(1000);
    gpio4[10]=0x07ffff00;dir4(false);
    ctl4(0x8002);wait4(150000);ctl4(2);
    uint64_t end=counter()+GET(cntfrq_el0);
    while(!(gpio4[13]&16))if(counter()>end){report("CIA RESET");return;}
    ctl4(0x8001);wait4(100000);ctl4(0x8002);wait4(150000);ctl4(2);
    wait4(10000);
    unsigned cra;
    if(!cia4(14,false,&cra))return;
    value("CIA CRA",cra);
    keyboard4=cra!=255 && !(cra&64);
}
static void poll_keys4(void){
    static uint64_t next;
    if(!keyboard4 || counter()<next)return;
    next=counter()+GET(cntfrq_el0)/1000;
    unsigned icr,sdr,cra;
    if(!cia4(13,false,&icr) || !(icr&8) || icr==255 ||
       !cia4(12,false,&sdr) || !cia4(14,false,&cra) || cra==255)return;
    cra=(cra&0xaf)|64;
    if(!cia4(14,true,&cra))return;
    wait4(90);cra&=~64;
    if(cia4(14,true,&cra))capture(&pad4,sdr);
}
#undef OUT4
#undef PIN4

#include "reset4.h"
static bool reset_keys4(void){
    static struct reset4_state state;
    unsigned op=q4[0];
    enum reset4_action action=reset4_step(&state,counter(),GET(cntfrq_el0),
        !(gpio4[13]&16),op==1 || (op>=4 && op<=FAT4_WRITE));
    if(action==REBOOT4){
        /* BCM2711 PM watchdog. CPU0 is the only SD controller owner. */
        volatile uint32_t *pm=(void*)0xfe100000;
        report("CM4 KEY RESET");
        asm volatile("dsb sy":::"memory");
        uint32_t ctrl=pm[0x1c/4];
        pm[0x24/4]=0x5a00000a;
        pm[0x1c/4]=0x5a000020|(ctrl&0x00ffffcf);
        asm volatile("dsb sy":::"memory");
        for(;;)asm volatile("wfe");
    }
    return action!=RUN4;
}
