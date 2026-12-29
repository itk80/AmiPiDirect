/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include "../../../Hardware/usb/usb_port.h"
#define USB31_PA 0x68600000u
#define UNITS31 (USB_PORTS*USB_LUNS)
/* CPU0 publishes media in BE format. Only CPU1 can touch PPC mappings. */
struct Wire31 {
    uint8_t lock,state;
    unsigned changes,n;
    struct UsbLun media[UNITS31];
    unsigned unit,change,count,hi,lo,rc,actual;
    uint8_t data[USB_IO_BYTES];
};
_Static_assert(sizeof(struct Wire31)<0x20000,"wire size");
/* ARM producer sees the PPC counter byte-reversed, including at carry. */
static inline unsigned next_change31(unsigned be){
    return __builtin_bswap32(__builtin_bswap32(be)+1u);
}
static inline void flip31(struct UsbLun *x){
    x->blocks=__builtin_bswap64(x->blocks);
    x->block_bytes=__builtin_bswap32(x->block_bytes);
    x->change=__builtin_bswap32(x->change);
    x->generation=__builtin_bswap32(x->generation);
}
static inline void pump31(struct UsbPort *p,struct Wire31 *w){
    if(!__atomic_test_and_set(&w->lock,__ATOMIC_ACQUIRE)){
        if(w->changes!=p->global_change && w->n<=UNITS31){
            p->next_unit=w->n;p->global_change=w->changes;
            for(unsigned i=0;i<w->n;i++)p->unit[i].media=w->media[i];
        }
        __atomic_clear(&w->lock,__ATOMIC_RELEASE);
    }
    unsigned state=__atomic_load_n(&w->state,__ATOMIC_ACQUIRE);
    if(state==2){
        if(p->state==UP_RUNNING){
            if(p->epoch==p->batch.epoch){
                p->result=w->rc;p->actual=w->actual;p->done=p->batch.id;
                if(!w->rc && w->actual!=p->batch.count)p->result=UP_IO;
                if(!p->result)usbCopy(p->data,w->data,p->batch.bytes);
                p->state=UP_FINISHED;
            }else p->state=UP_IDLE;
        }
        __atomic_store_n(&w->state,0,__ATOMIC_RELEASE);
    }else if(!state && p->state==UP_QUEUED){
        w->unit=p->batch.unit;w->change=p->batch.change;w->count=p->batch.count;
        w->hi=p->batch.lba>>32;w->lo=p->batch.lba;
        p->state=UP_RUNNING;
        __atomic_store_n(&w->state,1,__ATOMIC_RELEASE);
    }
}
