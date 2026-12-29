/* SPDX-License-Identifier: MPL-2.0 */
#include "irq.h"
#include "../classic_bus.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    struct RxWake r={0};
    struct ClassicBus b={.intena=0x4028};
    assert(!rx_tick(&r,1));
    assert(rx_arm(&r,1) && !rx_tick(&r,0));
    if(rx_tick(&r,1))b.intreq|=8;
    assert(bus_ipl(&b)==2 && r.flags==3 && !rx_tick(&r,1));
    b.intreq|=32;
    assert(bus_ipl(&b)==3);
    assert(!rx_arm(&r,0) && !rx_tick(&r,1) && b.intreq==40);
    for(int i=0;i<3;i++){
        assert(rx_arm(&r,1) && rx_tick(&r,1));
        for(int j=0;j<20;j++)assert(!rx_tick(&r,1));
    }
    assert(!rx_arm(&r,1) && !rx_tick(&r,1) && r.raised==4);
    puts("PASS APWF arm, PORTS, VBlank, no storm, missed IRQ fallback");
}
