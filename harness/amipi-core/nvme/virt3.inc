/* SPDX-License-Identifier: MPL-2.0 */
#include "clone.h"
static struct port3 testport;
static int simulate(unsigned op,unsigned a,unsigned n,uint8_t *b){
    struct port3 *p=&testport;
    p->op=op;put3(p->first,a);put3(p->count,n);
    if(op==WRITE3)for(unsigned i=0;i<512*n;i++)p->data[i]=b[i];
#ifdef N8
    p->state=1;
    pump8(p);
    if(p->state==1 && !pending8.active)return 0;
    while(p->state==1)pump8(p);
    if(p->state!=2)return 0;
#else
    if(!serve3(p))return 0;
#endif
    if(op==READ3)for(unsigned i=0;i<512*n;i++)b[i]=p->data[i];
    return 1;
}
#ifdef N5
static void note5(const char *s,unsigned a){metric1(s,a);}
static int trial3(void){
#ifdef DIRECT_CARD
    uint8_t mbr[512];
    if(!simulate(READ3,0,1,mbr) || !slice5(mbr))return 0;
    mbr[432]^=1;
    if(slice5(mbr))return 0;
    for(unsigned i=0;i<65536;i++)src3[i]=i*23+(i>>9);
    if(!simulate(READ3,START5+4096,128,dst3))return 0;
#ifdef SECOND_BOOT
    if(!same3(src3,dst3,65536))return 0;
    report("DIRECT NVME REBOOT PASS");
    return 1;
#else
    if(same3(src3,dst3,65536))return 0;
#endif
#endif
    struct source3 test={SOURCE5,START5,LENGTH5,0,simulate,note5};
    if(eligible3(&test))return 0;
    if(simulate(WRITE3,0,1,src3)||simulate(WRITE3,MARK3,1,src3)||
       simulate(WRITE3,START5+4095,2,src3)||simulate(WRITE3,START5+LENGTH5-1,2,src3))return 0;
    for(unsigned i=0;i<4096;i++)src3[i]=i*23+(i>>7);
    unsigned a=START5+4096;
    if(!simulate(WRITE3,a,8,src3)||!simulate(FLUSH3,0,0,0)||
       !simulate(READ3,a,8,dst3)||!same3(src3,dst3,4096))return 0;
#ifdef N7
    for(unsigned i=0;i<65536;i++)src3[i]=i*23+(i>>9);
    unsigned sizes[]={1,8,9,16,17,63,64,127,128};
    for(unsigned i=0;i<sizeof sizes/sizeof *sizes;i++){
        unsigned n=sizes[i];
        if(!simulate(WRITE3,a,n,src3)||
#ifdef N8
           pool1.sq[1][((seq1[1]-1)&7)*16+12]!=((1u<<30)|(n-1))||
#else
           !simulate(FLUSH3,0,0,0)||
#endif
           !simulate(READ3,a,n,dst3)||!same3(src3,dst3,512*n))return 0;
    }
    report("N7 PRP PASS");
#ifdef N8
    if(!pending8.index || pending8.active)return 0;
    report("N8 FUA PASS");
    /* Synthetic stale CID at the end of the disposable QEMU run.
     * No active DMA. Refuse the reply and all further commands. */
    unsigned index=seq1[1];
    pending8.index=index;pending8.active=1;pending8.op=2;
    pool1.cq[1][(index&7)*4+3]=(((index>>3)^1)&1)<<16 | (index&65535);
    if(complete8()!=-1 || !failed1 || simulate(READ3,a,1,dst3))return 0;
    report("N8 STALE CQ REJECTED");
#endif
#endif
    report("N5 RANGE FLUSH READBACK OK");
    return 1;
}
#else
static int source(unsigned a,unsigned n,uint8_t *b){
    for(unsigned i=0;i<512*n;i++)b[i]=(a+i/512)*17+i;
    return 1;
}
static void log3(const char *s,unsigned v){metric1(s,v);}
static int trial3(void){
    struct source3 s={4097,32,4000,source,simulate,log3};
    if(eligible3(&s)||!seal3(&s,1,0)||eligible3(&s)||clone3(&s))return 0;
    for(unsigned j=0;j<512;j++)src3[j]=0;
    if(!simulate(WRITE3,MARK3,1,src3)||!clone3(&s)||!eligible3(&s)||clone3(&s))return 0;
    s.size--;
    return !eligible3(&s);
}
#endif
