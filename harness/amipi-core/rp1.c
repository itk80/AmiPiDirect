/* SPDX-License-Identifier: MPL-2.0
 * D13 wire contract and PIO instructions from the project's emu68-pi5
 * src/pistorm/ps_bcm2712_protocol.c and src/bcm2712/support_bcm2712.c.
 * No access to MMIO here. All messages are serialized independently of EL1 endian. */
#include "rp1.h"
static void store(uint8_t *p,uint32_t n){
    for(unsigned i=0;i<4;i++)p[i]=n>>(8*i);
}
static unsigned load(const uint8_t *p){
    return p[0]|(p[1]<<8)|(p[2]<<16)|((uint32_t)p[3]<<24);
}
static unsigned native(unsigned n){
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    return __builtin_bswap32(n);
#else
    return n;
#endif
}
static bool step(struct rp_link *l,enum rp_stage s){
    return l->io.stage(l->io.ctx,s);
}
static bool message(struct rp_link *l,uint8_t *p,unsigned code,unsigned len,unsigned expected){
    store(p,code*65536u+len);
    return l->io.mail(l->io.ctx,p,expected) && load(p)==expected;
}
static bool pio(struct rp_link *l,unsigned op,unsigned len,const unsigned *args,unsigned result){
    uint8_t p[256];
    for(unsigned i=0;i<(len+3)/4;i++)store(p+4+i*4,args[i]);
    return message(l,p,l->base+op,len,4) && load(p+4)==result;
}
#define CALL(op,len,...) pio(l,op,len,(const unsigned[]){__VA_ARGS__},0)
static bool discover_pio(struct rp_link *l){
    uint8_t p[256];
    if(!message(l,p,1,0,20))return false;
    store(p+4,0x50494f20);
    if(!message(l,p,2,4,8))return false;
    l->base=load(p+4);
    if(!l->base || l->base>0x7fff-22 || load(p+8)<=22)return false;
    return true;
}
static bool setup(struct rp_link *l){
    if(!discover_pio(l))return false;
    if(!step(l,PROGRAM))return false;
    /* The backend returns both PIO slots unclaimed, disabled and empty. */
    unsigned tx[17]={10,0x300390a0,0xa3427008,0xb3426008,0xa3427008,0xb3426008};
    unsigned rx[17]={0x000a0004,0x40082006,0x40082086};
    if(!pio(l,1,68,tx,0)||!pio(l,1,68,rx,10))return false;
#ifndef D14_BUS
    if(!CALL(4,2,3))return false;
#endif
    for(unsigned pin=7;pin<=23;pin++)
        if(!CALL(21,2,pin)||!CALL(22,4,pin|(7u<<16)))return false;
    /* TX idle high before enabling outputs. */
    return CALL(12,12,0,128,0xff80) && CALL(13,12,0,0xff80,0xff88)
        && CALL(7,20,0,0x18000,0x9000,0x400c0000,0x20801c08)
        && CALL(10,2,0) && CALL(13,12,1,0,0xff0040)
        && CALL(7,20,0xa0001,0x10000,0xd500,0x800d0000,0x80000)
        && CALL(10,2,1) && step(l,ARM_RX) && CALL(20,8,1,0x80000001u) && CALL(14,4,0x10003)
        && step(l,RELEASE);
}
void rp_stop(struct rp_link *l){
    if(!l || !l->io.stage)return;
    l->active=false;
    if(!step(l,QUIESCE))l->unsafe=true;
}
static enum rp_error fail(struct rp_link *l,enum rp_error error){
    l->failed_at=l->pos;
    rp_stop(l);
    return error;
}
static enum rp_error read_response(struct rp_link *l,unsigned cmd,unsigned n,uint32_t *data){
    unsigned seq=l->seq%15+1;
    unsigned last=(l->pos+n-1)%RP_WORDS,next=(last+1)%RP_WORDS;
    if(l->io.ring[l->pos]||l->io.ring[last])return fail(l,RP_PROTOCOL);
    cmd|=cmd==0x30010000?seq:seq<<24;
    if(!l->io.send(l->io.ctx,&cmd,1)||!l->io.poll(l->io.ctx,next))return fail(l,RP_TIMEOUT);
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    unsigned hi=native(l->io.ring[last]),lo=native(l->io.ring[l->pos]);
    if((hi>>16)!=((seq<<1)|(n==2?0x8001:0)))return fail(l,RP_PROTOCOL);
    *data=(lo&65535)|(n==2?hi<<16:0);
    l->io.ring[l->pos]=0;
    l->io.ring[last]=0;
    __atomic_thread_fence(__ATOMIC_RELEASE);
    l->pos=next;l->seq=seq;
    return RP_OK;
}
static enum rp_error probe(struct rp_link *l,struct rp_io io){
    if(!l||l->active||l->unsafe||!io.stage||!io.mail||!io.send||!io.poll||!io.ring)return RP_SETUP;
    *l=(struct rp_link){.io=io};
    if(!step(l,HOLD)||!step(l,IDENTIFY))return fail(l,RP_SETUP);
    for(unsigned i=0;i<RP_WORDS;i++)io.ring[i]=0;
    __atomic_thread_fence(__ATOMIC_RELEASE);
    if(!setup(l))return fail(l,RP_SETUP);
    for(unsigned i=0;i<15;i++){
        unsigned value;
        enum rp_error e=read_response(l,0x30010000,2,&value);
        if(e)return e;
        if(!(value>>16)||(value>>16)==65535||(i && (value>>16)!=(l->status>>16)))
            return fail(l,RP_PROTOCOL);
        l->status=value;
#ifdef D14_BUS
        if((value>>16)!=0x5032 || ((value>>13)&7)!=1)return fail(l,RP_PROTOCOL);
#endif
    }
    return RP_OK;
}
enum rp_error rp_start(struct rp_link *l,struct rp_io io){
    enum rp_error e=probe(l,io);
    if(e)return e;
    /* Status alone cannot authorize cycles without bus ownership. */
    if(!(l->status&1))return fail(l,RP_PROTOCOL);
    l->active=true;
    return RP_OK;
}
enum rp_error rp_cycle(struct rp_link *l,uint32_t addr,unsigned bytes,bool write,uint32_t *data){
    if(!l||!l->active)return RP_OFFLINE;
    if(!data||(bytes!=1&&bytes!=2&&bytes!=4)||addr>0x1000000-bytes||
       (bytes>1 && (addr&1)))return RP_RANGE;
    unsigned mask=bytes==4?~0u:bytes==2?65535:255;
    if(write){
        unsigned words[]={((bytes-1)<<24)|addr,*data&mask};
        if(!l->io.send(l->io.ctx,words,2)||!step(l,FENCE))return fail(l,RP_TIMEOUT);
        return RP_OK;
    }
    unsigned cmd=bytes==1?0x10000000:bytes==2?0xc0000000:0xe0000000;
    enum rp_error e=read_response(l,cmd|addr,bytes==4?2:1,data);
    if(!e)*data&=mask;
    return e;
}

enum rp_error rp_block(struct rp_link *l,uint32_t addr,uint8_t *data,unsigned len,
                       bool write,unsigned *confirmed){
    if(!confirmed)return RP_RANGE;
    *confirmed=0;
    if(!data || !len || len>4096 || addr>0x200000-len)return RP_RANGE;
    while(len){
        unsigned n=(addr&1)?1:len>=4?4:len>=2?2:1;
        uint32_t v=0;
        if(write)for(unsigned i=0;i<n;i++)v=(v<<8)|data[i];
        enum rp_error err=rp_cycle(l,addr,n,write,&v);
        if(err)return err;
        if(!write)for(unsigned i=0;i<n;i++)data[i]=v>>(8*(n-1-i));
        *confirmed+=n;
        addr+=n;len-=n;data+=n;
    }
    return RP_OK;
}

#ifdef D14_BUS
#include "ps32.inc"
#endif
