/* SPDX-License-Identifier: MPL-2.0 */
#define DIRECT_RTG_VBL
#include "../classic_bus.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    struct ClassicBus s;
    bus_reset(&s,0);
    bus_sync(&s,20000000);
    assert(s.intreq==32);
    s.intreq=0;
    for(unsigned i=1;i<=60;i++){
        uint64_t t=20000000ull+i*1000000000ull/60;
        bus_scan(&s,t,i);bus_sync(&s,t);
        assert(s.intreq==32);
        s.intreq=0;
        bus_scan(&s,t+10000000,i);bus_sync(&s,t+10000000);
        assert(!s.intreq && s.ticks==e_ticks(t+10000000));
    }
    bus_sync(&s,1050000000);
    assert(!s.scan_active && s.intreq==32);
    s.intreq=0;
    bus_sync(&s,1060000000);assert(s.intreq==32);
    bus_scan(&s,1070000000,UINT32_MAX);s.intreq=0;
    bus_scan(&s,1080000000,0);assert(s.intreq==32);
    puts("PASS D26 PAL, RTG, no duplicate, fallback, wrap and E-clock");
}
