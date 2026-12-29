/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <stdio.h>
#include "scan.h"
#include "../classic_bus.h"
#ifdef DIRECT_RTG_VBL
#error incompatible frame sources
#endif
int main(void){
    struct ClassicBus s;
    bus_reset(&s,0);
    unsigned pal=0,rtg=0,last=~29u;
    assert(!scan_read(0x60,1,0,0) && !scan_read(0x64,1,1,1));
    assert(scan_read(0x60,1,1,0)==SCAN_ID);
    for(unsigned i=1;i<=1000;i++){
        uint32_t seq=scan_read(0x64,~29u+i*60/1000,1,0);
        rtg+=seq!=last;last=seq;
        bus_sync(&s,i*1000000ull);
        pal+=!!(s.intreq&32);s.intreq=0;
    }
    assert(pal==50 && rtg==60 && s.ticks==709379);
    puts("PASS D27 PAL 50, RTG 60, wrap, E-clock, CPU2 offline");
}
