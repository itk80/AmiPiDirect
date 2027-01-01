/* SPDX-License-Identifier: MPL-2.0
 * CPU1 owns the transaction. This area is reserved for COW in non-RW
 * profiles. The QEMU D49 sector overlay is in a separate region. */
#include "gate.h"
_Static_assert(sizeof(struct dm_work)<=0xc00000,"gate workspace");
#ifndef D49_DISK
#define DM_TAIL
extern unsigned dm_capacity(void),dm_extra(int);
extern int dm_secondary(unsigned,unsigned,uint8_t *,unsigned);
static unsigned dm_disk;
static int dm_data(unsigned a,unsigned n,uint8_t *p,int write){
#ifdef CM5_DATA
    if(dm_disk==8)return data_io(a,n,p,write);
#endif
    if(n>dm_capacity() || a>dm_capacity()-n)return 0;
    while(n){
        unsigned step=n>8?8:n;
        if(!dm_secondary(a,step,p,write))return 0;
        a+=step;p+=step*512;n-=step;
    }
    return 1;
}
static int dm_table2(unsigned a,unsigned n,uint8_t *p,int write){
    return dm_secondary(a,n,p,write?2:0);
}
#endif
static int dm_io(unsigned a,unsigned n,uint8_t *p,int write){
    if(a>=DM_AREA||!n||n>8||n>DM_AREA-a)return 0;
#ifdef D49_DISK
    if(write)return n==1 && !cow_put(a,n,p);
    if(semi(10,handle,(262144ull+a)*512,0)||semi(6,handle,(uintptr_t)p,n*512))return 0;
    cow_get(a,n,p);
    return 1;
#else
    extern int dm_store(unsigned,uint8_t *);
    return write ? n==1 && dm_store(a,p) : direct_emmc_read(a,n,p);
#endif
}
static struct dm dm_state={.work=(void*)AT(0x5b400000),.result=2,.io=dm_io};
static unsigned dm_time(void){return GET(cntpct_el0)/GET(cntfrq_el0);}
static unsigned dm_access(unsigned i,unsigned v,int wr){
#ifdef D49_DISK
    dm_state.size=8388608;
#else
    dm_state.extra=dm_extra;
    dm_expire(&dm_state,dm_time());
    if(wr && i==42 && !dm_state.active && (v&0xffffff00u)==0x444d0100u){
        unsigned u=v&255;
        if(u && (u!=2 || !dm_capacity()))return dm_state.result=2;
        dm_state.unit=u;
        dm_state.io=u?dm_table2:dm_io;
        dm_state.size=u?dm_capacity():sectors;
    }
#endif
#ifdef D58
    if(wr && i==42 && state58()!=IDLE58)return dm_state.result=2;
#endif
    return dm_port(&dm_state,i,v,wr,dm_time());
}

#ifdef DM_ASYNC
static int dm_async_local(unsigned a,unsigned n,uint8_t *p,unsigned write){
#ifdef CM5_DATA
    if(dm_disk==8)return data_io(a,n,p,write);
#endif
    if(write && a<DM_AREA)return dm_stage(&dm_state,dm_disk,a,n,p,dm_time());
    return dm_disk && dm_data(a,n,p,write);
}
#endif
