/* SPDX-License-Identifier: MPL-2.0
 * CPU1 submits synchronously. CPU0 owns PCIe1 and checks bounds again.
 * A timeout permanently retires the mailbox until a cold start. */
#include "data.h"
static int data_failed;
static unsigned data_stage(void){
    struct port3 *p=(void*)AT(PORT3);
    return data_failed?0:__atomic_load_n(&p->reserved[0],__ATOMIC_ACQUIRE);
}
static unsigned data_size(void){return data_stage()==DATA_READY?NV4_SPAN:0;}
static int data_io(unsigned a,unsigned n,uint8_t *b,unsigned write){
    struct port3 *p=(void*)AT(PORT3);
    if(!data_size() || !data_range(a,n) || __atomic_load_n(&p->state,__ATOMIC_ACQUIRE))return 0;
    p->op=write?WRITE3:READ3;
    put3(p->first,a);put3(p->count,n);
    if(write)memcpy(p->data,b,n*512);
    uint64_t start=GET(cntpct_el0),limit=3*GET(cntfrq_el0);
    __atomic_store_n(&p->state,1,__ATOMIC_RELEASE);
    unsigned s;
    while((s=__atomic_load_n(&p->state,__ATOMIC_ACQUIRE))==1)
        if(GET(cntpct_el0)-start>limit){data_failed=1;return 0;}
    if(s!=2){data_failed=1;return 0;}
    if(!write)memcpy(b,p->data,n*512);
    __atomic_store_n(&p->state,0,__ATOMIC_RELEASE);
    return 1;
}
