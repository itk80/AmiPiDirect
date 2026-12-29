/* SPDX-License-Identifier: MPL-2.0
 * APWF one-shot for the existing amigappc-net.device PORTS handler.
 * Only the PPC core touches the latch. Leave CIA and INTREQ clearing to OS4. */
#pragma once
struct RxWake {unsigned flags, ticks, missed, raised;};
static inline unsigned rx_arm(struct RxWake *r,unsigned value){
    if(!(value&1) && (r->flags&2))r->missed=0;
    r->flags=(value&1) && r->missed<3;
    r->ticks=0;
    return r->flags;
}
static inline int rx_tick(struct RxWake *r,int ready){
    if(r->flags==3){
        if(++r->ticks>=20){r->flags=0;r->missed++;}
        return 0;
    }
    if(!r->flags || !ready)return 0;
    r->flags=3;r->raised++;
    return 1;
}
