/* SPDX-License-Identifier: MPL-2.0
 * QEMU virt, modern MMIO split virtqueues, no offload, polling only. */
enum { VQ=8, VH=12 };
struct queue {
    struct {uint64_t pa;uint32_t len;uint16_t flags,next;} d[VQ];
    struct {uint16_t flags,idx,ring[VQ],event;} avail;
    volatile struct {uint16_t flags,idx;struct {uint32_t id,n;} used[VQ];} done;
    uint16_t seen;
    uint8_t packet[VQ][2048];
};
static struct queue queues[2] __attribute__((aligned(4096)));
static uintptr_t vio;
#define V(a) IO(vio+(a))
static void enqueue(unsigned q,unsigned i){
    struct queue *v=&queues[q];
    unsigned idx=v->avail.idx;
    v->avail.ring[idx%VQ]=i;
    fence();
    v->avail.idx=idx+1;
    fence();
    V(0x50)=q;
}
static bool virt_init(void){
    for(vio=0xa000000;vio<0xa004000;vio+=512)
        if(V(0)==0x74726976 && V(4)==2 && V(8)==1)break;
    if(vio==0xa004000)return false;
    V(0x70)=0;
    if(V(0x70))return false;
    V(0x70)=3;
    for(unsigned i=0;i<2;i++){
        V(0x14)=i;
        unsigned bit=i?1:32;
        if(!(V(0x10)&bit))return false;
        V(0x24)=i;V(0x20)=bit;
    }
    V(0x70)=11;
    if(!(V(0x70)&8))return false;
    for(unsigned i=0;i<6;i++)mac[i]=rd8(vio+256+i);
    for(unsigned q=0;q<2;q++){
        struct queue *v=&queues[q];
        V(0x30)=q;
        if(V(0x34)<VQ || V(0x44))return false;
        V(0x38)=VQ;
        V(0x80)=(uintptr_t)v->d;V(0x84)=0;
        V(0x90)=(uintptr_t)&v->avail;V(0x94)=0;
        V(0xa0)=(uintptr_t)&v->done;V(0xa4)=0;
        for(unsigned i=0;i<VQ;i++){
            v->d[i].pa=(uintptr_t)v->packet[i];
            v->d[i].len=2048;v->d[i].flags=q?0:2;
        }
        v->avail.flags=1;fence();V(0x44)=1;
    }
    V(0x70)=15;
    for(unsigned i=0;i<VQ;i++)enqueue(0,i);
    return true;
}
static unsigned virt_receive(uint8_t *frame){
    struct queue *v=&queues[0];
    if(v->seen==v->done.idx)return 0;
    fence();
    unsigned at=v->seen++%VQ,i=v->done.used[at].id,n=v->done.used[at].n;
    if(i>=VQ)return 0;
    n=n>=VH+14 && n<=VH+1514?n-VH:0;
    for(unsigned j=0;j<n;j++)frame[j]=v->packet[i][j+VH];
    enqueue(0,i);
    return n;
}
static bool virt_send(const uint8_t *frame,unsigned n){
    struct queue *v=&queues[1];
    if(v->avail.idx!=v->done.idx || n>1514)return false;
    fence();
    for(unsigned j=0;j<n;j++)v->packet[0][j+VH]=frame[j];
    v->d[0].len=n+VH;
    enqueue(1,0);
    return true;
}
