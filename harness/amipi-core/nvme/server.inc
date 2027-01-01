/* SPDX-License-Identifier: MPL-2.0 */
#include "port.h"
#ifdef CM5_DATA
#include "data.h"
#endif
#ifdef N5
#include "n5.h"
#endif
static struct block0 media3;
static int serve3(struct port3 *p){
    unsigned a=get3(p->first),n=get3(p->count);
    if(!media3.blocks||failed1)return 0;
#ifdef CM5_DATA
    if(!data_request(p->op,a,n))return 0;
    a+=NV4_BASE;
#endif
#ifdef DIRECT_COW
    if(p->op!=READ3)return 0;
#endif
#if defined(N3_CLONE) || defined(N5)
    if(p->op==FLUSH3 && !n)return flush2();
#endif
    if(!n || n>128 || a>=media3.blocks || n>media3.blocks-a)return 0;
#ifdef N5
    if(p->op==WRITE3 && !writable5(a,n))return 0;
#endif
    unsigned step=media3.max_io;
    if(!step||step>128)return 0;
    for(unsigned i=0;i<n;i+=step){
        unsigned m=n-i>step?step:n-i;
        uint8_t *b=p->data+i*512;
        if(p->op==READ3){
            if(!read0(&media3,a+i,m,b,m*512))return 0;
#if defined(N3_CLONE) || defined(N5) || defined(CM5_DATA)
        }else if(p->op==WRITE3){
            if(!store2(&media3,a+i,m,b))return 0;
#endif
        }else return 0;
    }
#ifdef CM5_DATA
    if(p->op==WRITE3 && !flush2())return 0;
#endif
    return 1;
}
#ifdef N8
/* p remains owned by CPU0 until release. Requests exceeding MDTS use
 * the bounded, sequential splitter with FUA on each fragment. */
static void pump8(struct port3 *p){
    if(__atomic_load_n(&p->state,__ATOMIC_ACQUIRE)!=1)return;
    unsigned n=get3(p->count);
    int ok;
    if(pending8.active){
        int result=complete8();
        if(!result)return;
        ok=result>0;
        if(ok && pending8.op==2){
            for(unsigned k=0;k<n*64;k++){
                uint64_t word=pool1.words[k];
                __builtin_memcpy(p->data+k*8,&word,8);
            }
        }
    }else{
        pending8.launching=media3.bytes==512 && n<=media3.max_io;
        ok=serve3(p);
        pending8.launching=0;
        if(pending8.active)return;
    }
    __atomic_store_n(&p->state,ok?2:3,__ATOMIC_RELEASE);
}
#endif
#ifndef N2_VIRT
static void poll3(void){
    struct port3 *p=(void*)PORT3;
#ifdef N8
    pump8(p);
#else
    if(__atomic_load_n(&p->state,__ATOMIC_ACQUIRE)==1){
        int ok=serve3(p);
        __atomic_store_n(&p->state,ok?2:3,__ATOMIC_RELEASE);
    }
#endif
}
#endif
