/* SPDX-License-Identifier: MPL-2.0 */
#include "wire.h"
#include "../../../Hardware/usb/usb_dwc2.h"
#define usbControl usbDwc2Control
#define usbBulk usbDwc2Bulk
#define usbClearHalt usbDwc2ClearHalt
#define usbHostPoll usbDwc2Poll
#include "../../../Hardware/usb/usb_storage.c"
static struct UsbStorage storage;
static struct Wire31 *const w=(void*)USB31_PA;
static unsigned port[UNITS31],lun[UNITS31],units;
void start31(struct UsbHost *h){
    *w=(struct Wire31){0};
    usbStorageInit(&storage,h);
}
void step31(uint64_t us){
    static uint64_t next;
    if(us>=next){
        next=us+250000;
        usbStorageScan(&storage);
        if(!__atomic_test_and_set(&w->lock,__ATOMIC_ACQUIRE)){
            for(unsigned i=0;i<USB_PORTS;i++)for(unsigned j=0;j<USB_LUNS;j++){
                struct UsbLun m=storage.lun[i][j];
                unsigned k=0;
                while(k<units && (port[k]!=i || lun[k]!=j))k++;
                if(k==units){
                    if(!m.present)continue;
                    port[k]=i;lun[k]=j;units++;
                }
                flip31(&m);
                if(w->media[k].change!=m.change || w->media[k].present!=m.present){
                    w->media[k]=m;w->changes=next_change31(w->changes);
                }
            }
            w->n=__builtin_bswap32(units);
            __atomic_clear(&w->lock,__ATOMIC_RELEASE);
        }
    }
    if(__atomic_load_n(&w->state,__ATOMIC_ACQUIRE)!=1)return;
    unsigned k=__builtin_bswap32(w->unit),n=__builtin_bswap32(w->count);
    unsigned rc=UP_ABSENT,done=0;
    if(k<units){
        unsigned i=port[k],j=lun[k];
        struct UsbLun *m=&storage.lun[i][j];
        if(m->present && m->change==__builtin_bswap32(w->change)){
            uint64_t a=((uint64_t)__builtin_bswap32(w->hi)<<32)|__builtin_bswap32(w->lo);
            if(!n)rc=UP_OK;
            else if(m->block_bytes && n<=USB_IO_BYTES/m->block_bytes)
                rc=usbStorageReadWrite(&storage,i,j,a,w->data,n,0,&done)?UP_IO:UP_OK;
        }
    }
    w->actual=__builtin_bswap32(done);w->rc=__builtin_bswap32(rc);
    __atomic_store_n(&w->state,2,__ATOMIC_RELEASE);
}
