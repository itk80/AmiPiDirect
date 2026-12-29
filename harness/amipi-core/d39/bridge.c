/* SPDX-License-Identifier: MPL-2.0
 * CPU1, BE. Extension above the last inquiry word on the existing I/O page.
 * Staging only. CPU0 never receives a PPC pointer. No deferred guest writes. */
#include "port.h"
struct UsbPort;
unsigned __real_usbPortAccess(struct UsbPort *,unsigned,int,int,unsigned);
#ifdef TEST39
extern struct bus39 model39;
extern uint8_t chip39[0x200000];
#define WIRE39 (&model39)
#define CHIP39(a) (chip39+(a))
#else
#define WIRE39 ((struct bus39 *)(0xffffff9000000000ull+BUS39_PA))
#define CHIP39(a) ((uint8_t *)(0xffffff904c000000ull+(a)))
#endif
unsigned __wrap_usbPortAccess(struct UsbPort *p,unsigned off,int size,int wr,unsigned v){
#ifdef D40
#ifdef D41
    if(off==0xdc && size==4 && !wr)return ID41;
#endif
    if(off==0xd8 && size==4 && !wr)return ID40;
#endif
    if(off<0xc0||off>0xd4||size!=4||(off&3))return __real_usbPortAccess(p,off,size,wr,v);
    struct bus39 *s=WIRE39;
    static unsigned addr,count,offset,result;
    unsigned st=getstate39(s);
    if(!wr){
        switch(off){
        case 0xc0:return BUS39_ID;
        case 0xc4:return st;
        case 0xc8:return st==2?s->rc:result;
        case 0xcc:return MAX39;
        case 0xd0:return BASE39;
        case 0xd4:return LIMIT39;
        }
    }
    if(off==0xc4 && v==RETIRE39 && st==2){state39(s,0);result=0;return 0;}
    if(off==0xc4 && v==COLLECT39 && st==2){
        if(!s->rc && s->op>=RECEIVE39 && s->op<=SECTOR39){
            for(unsigned i=0;i<count;i++)CHIP39(addr)[i]=s->data[i];
        }
        result=s->rc;state39(s,0);return result;
    }
    if(st)return BUSY39;
    if(off==0xc8){addr=v;return 0;}
    if(off==0xcc){count=v;return 0;}
    if(off==0xd0){offset=v;return 0;}
    if(off!=0xc4)return 0;
#ifdef D40
    if(v==BIND40||v==RELEASE40
#ifdef D41
        ||v==CHECK41
#endif
    ){
        if(addr<4096||addr>0x200000-MAX39||(addr&1)||count!=MAX39||offset){
            result=RANGE39;return result;
        }
        s->guest=addr;s->op=v;result=BUSY39;state39(s,1);return 0;
    }
#endif
    if(!count||count>MAX39||addr<4096||addr>0x200000-count||
       ((addr|count)&1)||v<SEND39||v>SECTOR39||
       (v<=RECEIVE39?!range39(offset,count):count!=512)){
        result=RANGE39;return result;
    }
    if(v==SEND39)for(unsigned i=0;i<count;i++)s->data[i]=CHIP39(addr)[i];
    s->op=v;s->offset=offset;s->size=count;result=BUSY39;
    state39(s,1);return 0;
}
