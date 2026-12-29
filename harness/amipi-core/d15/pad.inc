/* SPDX-License-Identifier: MPL-2.0 */
#include "input.h"
static struct Pad pad;
#include "hid.inc"
static bool sample_pad(void){
    unsigned joy,pra,pot,icr;
    if(rp_cycle(&ps,0xdff00a,2,false,&joy) ||
       rp_cycle(&ps,0xbfe001,1,false,&pra) ||
       rp_cycle(&ps,0xdff016,2,false,&pot) ||
       rp_cycle(&ps,0xbfed01,1,false,&icr))return false;
    if(icr&8){
        unsigned serial,cra;
        if(rp_cycle(&ps,0xbfec01,1,false,&serial) ||
           rp_cycle(&ps,0xbfee01,1,false,&cra))return false;
        unsigned pulse=(cra&0xaf)|64;
        if(rp_cycle(&ps,0xbfee01,1,true,&pulse))return false;
        pause_us(90);
        pulse&=~64;
        if(rp_cycle(&ps,0xbfee01,1,true,&pulse))return false;
        capture(&pad,serial);
    }
#ifdef DIRECT_HID
    joy=amigaInputBusRead(0xdff00a,2,joy);
    pra=amigaInputBusRead(0xbfe001,1,pra);
    pot=amigaInputBusRead(0xdff016,2,pot);
#endif
    unsigned buttons=(!(pra&64))|((!(pot&1024))<<1)|((!(pot&256))<<2);
    publish(&pad,(void*)0x68000000,joy,buttons);
    pad.polls++;
    return true;
}
#ifdef D35
#include "../d35/physical.inc"
#ifdef D39
#include "../d39/bus.inc"
#ifdef D40
#include "../d40/sync.inc"
#endif
#endif
#ifdef D38
#include "../d38/physical.inc"
#endif
#endif
void pad_poll(uint64_t now){
#ifdef D35
    poll35(now);
#ifdef D39
#ifdef D40
    service40(now);
#else
    poll39(now);
#endif
#endif
#ifdef D38
    poll38(now);
#endif
#endif
    static uint64_t next;
    if(!ps.active || now<next)return;
    next=now+freq/500;
#ifdef DIRECT_HID
    poll_hid();
#endif
    if(!sample_pad()){
        pad.error=ps.failed_at+1;
        logline("PAD FAIL");
        value_log("SLOT",ps.failed_at,4);
    }
}
void pad_stats(unsigned *s){
    s[0]=pad.polls;s[1]=pad.moved;s[2]=pad.keys;s[3]=pad.dropped;
    s[4]=pad.error;s[5]=ps.active;
}
