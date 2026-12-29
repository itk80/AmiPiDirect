/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include "wire.h"
static struct UsbPort p;
static struct Wire31 w;
static unsigned char dest[512];
static void *map(unsigned a,int wr){return a==4096 && wr?dest:0;}
static unsigned put31(unsigned r,unsigned v){return usbPortAccess(&p,r*4,4,1,v);}
int main(void){
    assert(next_change31(0xff000000u)==0x00010000u);
    assert(next_change31(0xffffffffu)==0);
    usbPortInit(&p,0,map,1);
    w.n=w.changes=1;
    w.media[0]=(struct UsbLun){.change=4,.present=1,.blocks=100,.block_bytes=512};
    pump31(&p,&w);
    put31(UP_SELECT,0);put31(UP_REQUEST,1);put31(UP_COUNT,1);put31(UP_EXPECT,4);
    put31(UP_BUFFER,4096);assert(put31(UP_COMMAND,UP_WRITE)==UP_PROTECTED);
    assert(put31(UP_COMMAND,UP_READ)==UP_ACCEPTED);
    pump31(&p,&w);assert(w.state==1 && w.count==1 && w.change==4);
    w.data[511]=42;w.state=2;w.actual=1;pump31(&p,&w);
    assert(!put31(UP_COMMAND,UP_COLLECT)&&dest[511]==42);
    put31(UP_RETIRE,1);put31(UP_REQUEST,2);
    assert(put31(UP_COMMAND,UP_READ)==UP_ACCEPTED);pump31(&p,&w);
    put31(UP_COMMAND,UP_RESET);w.state=2;pump31(&p,&w);
    assert(!p.done && p.state==UP_IDLE);
}
