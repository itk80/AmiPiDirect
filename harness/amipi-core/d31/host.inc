/* SPDX-License-Identifier: MPL-2.0 */
#include "wire.h"
static void *usb_map31(unsigned va,int wr){
    (void)wr;
    unsigned pa=va<0x1000000?0:video_translate(va);
    return pa?AT(pa):0;
}
static unsigned usb31(unsigned off,unsigned val,int wr){
    static struct UsbPort u;
    struct Wire31 *w=(void*)AT(USB31_PA);
    if(!u.ready)usbPortInit(&u,0,usb_map31,1);
    pump31(&u,w);
    unsigned r=usbPortAccess(&u,off,4,wr,val);
    if(u.state==UP_QUEUED)pump31(&u,w);
    return r;
}
