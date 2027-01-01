/* SPDX-License-Identifier: MPL-2.0
 * Host test of CM4 Ethernet routing and USB/CIA mailbox arbitration. */
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "../d15/input.h"
#define CM4_RUN 1
#define PEER 0x0a000002
static unsigned mode=1,ip=0x0a000001;
static uint32_t offer,attempts,xid;
static uint64_t retry,expire;
#include "live-net.h"
static uint8_t mac[6]={2,1,2,3,4,5};
static void copy6(void *d,const void *s){memcpy(d,s,6);}
static unsigned u16(const uint8_t *p){return (p[0]<<8)|p[1];}
static unsigned be(const uint8_t *p){return (u16(p)<<16)|u16(p+2);}
static bool tx_ready;
static bool gem_send(const uint8_t *p,unsigned n){assert(p && n==60);return tx_ready;}
#include "../d19/service.inc"
#include <sys/mman.h>
int main(void){
    void *p=mmap((void*)LINK_PA,sizeof *net,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    assert(p==net);
    net_on();net_poll();
    assert(net->ready && net->link && !memcmp(net->mac,mac,6));
    uint8_t frame[60]={[12]=8,[14]=0x45,[23]=17,[26]=10,[29]=2,[30]=10,[33]=1,[36]=26,[37]=212};
    assert(!deliver(frame,60));net->enabled=1;
    assert(!deliver(frame,60)); /* private UDP 6868 stays on CPU0 */
    frame[37]=145;assert(deliver(frame,60));
    assert(!memcmp(peek_frame(&net->rx)->data,frame,60));
    memcpy(reserve_frame(&net->tx)->data,frame,60);
    commit_frame(&net->tx,60);net_poll();assert(!net_out);
    tx_ready=true;net_poll();assert(net_out==1 && net_in==1 && ip==PEER);
    expire=50;
    assert(net4_step(true,false,51)==NET4_GUEST && ip==PEER);
    assert(net4_step(false,true,49)==NET4_DISPATCH && ip==PEER);
    assert(net4_step(false,true,50)==NET4_RESTART && !ip && xid==1);
    offer=1234;attempts=4;retry=80;
    assert(net4_step(false,true,79)==NET4_DISPATCH);
    assert(net4_step(false,true,80)==NET4_RESTART && !offer && !attempts && xid==2);
    attempts=1;
    assert(net4_step(false,false,100)==NET4_WAIT && !attempts);
    assert(net4_step(false,false,999999)==NET4_WAIT && xid==3);
    assert(net4_step(false,true,1000000)==NET4_DISPATCH);
    struct Pad pad={0};uint8_t box[8]={2,0,3,0,1,2,3};
    capture(&pad,~0xc0u);capture(&pad,~0xc1u);
    publish(&pad,box,0,0);assert(box[0]==2 && box[6]==3);
    box[0]=0;publish(&pad,box,0,0);assert(box[0]==1 && box[4]==0x60);
    box[0]=0;publish(&pad,box,0,0);assert(box[0]==1 && box[4]==0xe0);
}
