/* SPDX-License-Identifier: MPL-2.0
 * GPIO setup based on AmigaPPC aef28b15, see PROVENANCE.md.
 * Only for the LE controller worker with physical MMIO mappings.
 */
#include "radio.h"
uintptr_t radio_controller(const struct RadioPlatform *p){
    if(!p || !p->wireless)return 0;
    if((p->board==RPI4B || p->board==CM4) && p->chip==SOC2711)return 0xfe300000;
    if((p->board==RPI5 || p->board==CM5) &&
       (p->chip==SOC2712_C0 || p->chip==SOC2712_D0))return 0x1001100000ull;
    return 0;
}
static void field(const struct RadioPlatform *p, uintptr_t a,uint32_t mask,uint32_t value){
    p->write(a,(p->read(a)&~mask)|(value&mask));
}
static void wait_us(const struct RadioPlatform *p,uint32_t us){
    uint32_t t=p->micros();
    while((uint32_t)(p->micros()-t)<us)asm volatile("yield");
}
static const char *power_error;
const char *radio_power_error(void){return power_error;}
static int radio_enable(const struct RadioPlatform *p,unsigned state){
    unsigned reply=0;
    int rc=p->property(0x38041,129,state,&reply);
    if(rc<0)return 0;
    if(rc==1)return 1;
    /* A short or missing acknowledgement is not proof of failure.
       Confirm that the expander really switched the requested line. */
    return p->property(0x30041,129,0,&reply)==1 && reply==state;
}
int radio_prepare(const struct RadioPlatform *p,unsigned *hz){
    power_error="WIFI E4 CONFIG";
    uintptr_t host=radio_controller(p);
    if(!host || !hz || !p->read || !p->write || !p->micros)return 0;
    if(p->chip==SOC2711){
        unsigned reply=0;
        if(!p->property)return 0;
        power_error="WIFI E4A CLK ON";
        int rc=p->property(0x38001,1,1,&reply);
        if(rc<0)return 0;
        if(rc==0 || (reply&3)!=1){
            /* Some VC builds cannot set a running clock. Confirm state
             * with GET instead of guessing the controller frequency. */
            if(p->property(0x30001,1,0,&reply)!=1 || (reply&3)!=1)return 0;
        }
        power_error="WIFI E4B CLK RATE";
        if(p->property(0x30002,1,0,hz)!=1 || !*hz)return 0;
        field(p,0xfe20000c,0x3ffff000,0x3ffff000);
        field(p,0xfe2000ec,0xfff0,0x5540);
        power_error="WIFI E4C WL OFF";
        if(!radio_enable(p,0))return 0;
        wait_us(p,20000);
        power_error="WIFI E4D WL ON";
        if(!radio_enable(p,1))return 0;
        wait_us(p,150000);
        return 1;
    }
    const uintptr_t pins=0x107d504100ull,gio=0x107d508500ull;
    if(p->chip==SOC2712_C0){
        field(p,pins+12,0xff0f0000,0x44000000);
        field(p,pins+16,0xffff,0x3434);
        field(p,pins+36,0x03ffc000,0x02aa0000);
    }else{
        field(p,pins+8,0xff0f0000,0x11000000);
        field(p,pins+12,0xffff,0x1111);
        field(p,pins+20,0x3f000000,0x28000000);
        field(p,pins+24,0x3f,0x2a);
    }
    field(p,gio+8,1u<<28,0);
    field(p,gio+4,1u<<28,0);
    wait_us(p,20000);
    field(p,gio+4,1u<<28,1u<<28);
    wait_us(p,150000);
    field(p,host+0x400,0xc0000000,0x80000000);
    field(p,host+0x444,3,2);
    *hz=200000000;
    return 1;
}
