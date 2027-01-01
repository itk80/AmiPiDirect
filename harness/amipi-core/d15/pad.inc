/* SPDX-License-Identifier: MPL-2.0 */
#ifdef DIRECT_W4
#include "../../whdload/w4/media.h"
#endif
#include "input.h"
static struct Pad pad;
#include "cia-key.inc"
#include "hid.inc"
static bool sample_pad(void){
    unsigned joy,pra,pot;
    if(rp_cycle(&ps,0xdff00a,2,false,&joy) ||
       rp_cycle(&ps,0xbfe001,1,false,&pra) ||
       rp_cycle(&ps,0xdff016,2,false,&pot) ||
       !cia_key(0))return false;
#ifdef DIRECT_HID
    joy=amigaInputBusRead(0xdff00a,2,joy);
    pra=amigaInputBusRead(0xbfe001,1,pra);
    pot=amigaInputBusRead(0xdff016,2,pot);
#endif
#ifdef DIRECT_W4
    struct Media4 *m4=(void*)PLAY_PA;
    if(mget(&m4->session)){
        unsigned joy1,before=mget(&m4->stick);
        if(rp_cycle(&ps,0xdff00c,2,false,&joy1)){
            mstick(m4,before,0);
            return false;
        }
        mstick(m4,before,mjoy(joy1,pra,pot));
    }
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
    if(now<next)return;
#ifdef P2_RP1
    /* RP1 controllers do not depend on a live PiStorm transaction. */
    if(!ps.active && use_rp1_usb()){
        next=now+freq/500;
        poll_hid();
        unsigned joy=amigaInputBusRead(0xdff00a,2,0);
        unsigned pra=amigaInputBusRead(0xbfe001,1,255);
        unsigned pot=amigaInputBusRead(0xdff016,2,65535);
        unsigned buttons=(!(pra&64))|((!(pot&1024))<<1)|((!(pot&256))<<2);
        publish(&pad,(void*)0x68000000,joy,buttons);
        return;
    }
#endif
    if(!ps.active)return;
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
