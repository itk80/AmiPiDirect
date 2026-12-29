/* SPDX-License-Identifier: MPL-2.0 */
#include "rp_model.h"
#define CHECK(x) do { if(!(x))return __LINE__; } while(0)
int rp_test(void){
    struct peer p={0};
    p.regs=(struct rp_regs){&p,rd,wr,16};
    CHECK(!rp_dma_arm(&p.regs,RING_PA+1));
    CHECK(!rp_dma_wait(&p.regs,RING_PA,4096));
    struct rp_link l={0};
    struct rp_io io={&p,stage,mail,send,poll,ring};
    unsigned v=0;
    CHECK(!rp_attach(&p.rc,0xffffc000,16384));
    p.rc.train_ms=351;
    CHECK(rp_start(&l,io)==RP_SETUP && p.rc.elapsed_ms==350 && !p.mail_count);
    p.rc.train_ms=147;p.rc.broken_window=true;
    CHECK(rp_start(&l,io)==RP_SETUP && !p.rc.reserved && p.rc.elapsed_ms==150);
    p.rc.broken_window=false;
    CHECK(rp_start(&l,io)==RP_SETUP && !p.rc.bar[2] && p.rc.resets==2);
    p.rc.status=0;
    CHECK(rp_start(&l,io)==RP_SETUP && !p.mail_count && !p.rc.reservations);
    p.rc.chip=0x20001927;
    CHECK(rp_cycle(&l,0,1,false,&v)==RP_OFFLINE);
    CHECK(rp_start(&l,io)==RP_OK && l.status==0x50530001 && l.pos==30);
    CHECK(!p.rc.elapsed_ms && p.rc.resets==3 && p.rc.reserved && p.rc.reservations==1);
    CHECK(!rp_attach(&p.rc,RING_PA,sizeof ring));
    unsigned calls=p.mail_count;
    CHECK(calls==48 && p.status_count==15);
    CHECK(rp_cycle(&l,0x1bfe001,1,false,&v)==RP_RANGE);
    CHECK(rp_cycle(&l,0xdff001,2,true,&v)==RP_RANGE && !p.writes);
    CHECK(rp_cycle(&l,0xbfe001,1,false,&v)==RP_OK && v==255);
    v=3; CHECK(!rp_cycle(&l,0xbfe201,1,true,&v));
    v=0; CHECK(!rp_cycle(&l,0xbfe001,1,true,&v));
    CHECK(!rp_cycle(&l,0xbfe001,1,false,&v)&&v==252);
    v=0x1234abcd; CHECK(!rp_cycle(&l,0xdff180,4,true,&v));
    while(l.pos<4095)CHECK(!rp_cycle(&l,0xdff180,2,false,&v)&&v==0x1234);
    CHECK(!rp_cycle(&l,0xdff180,4,false,&v)&&v==0x1234abcd&&l.pos==1);
    static uint8_t chip[8192],src[4096],dst[4096];
    p.chip=chip;
    for(unsigned i=0;i<4096;i++)src[i]=(i*73u+17u)^(i>>5);
    unsigned done=0;
    CHECK(rp_block(&l,0x1fffff,src,2,true,&done)==RP_RANGE && !done);
    CHECK(rp_block(&l,0,src,4097,true,&done)==RP_RANGE && !done);
    CHECK(!rp_block(&l,4095,src,4096,true,&done) && done==4096);
    CHECK(!rp_block(&l,4095,dst,4096,false,&done) && done==4096);
    CHECK(!chip[4094] && !chip[8191]);
    for(unsigned i=0;i<4096;i++)CHECK(src[i]==chip[4095+i] && src[i]==dst[i]);
    unsigned issued=p.writes;
    p.lose_after_write=issued+2;
    CHECK(rp_block(&l,0,src,12,true,&done)==RP_TIMEOUT && done==4);
    CHECK(!p.owns_dma && !p.pins.out && !l.active && !p.rc.reserved);
    CHECK(rp_block(&l,0,src,12,true,&done)==RP_OFFLINE && !done);
    CHECK(p.writes==issued+2 && chip[7]==src[7] && !chip[8]);
    CHECK(!rp_start(&l,io) && p.rc.resets==4 && p.status_count==15);
    CHECK(!rp_block(&l,0,dst,8,false,&done) && done==8 && p.writes==issued+2);
    for(unsigned i=0;i<8;i++)CHECK(src[i]==dst[i]);
    p.no_grant=true;
    CHECK(rp_cycle(&l,0xbfe001,1,false,&v)==RP_TIMEOUT && !l.active);
    p.no_grant=false;
    CHECK(!rp_start(&l,io));
    p.wrong_tag=true;
    CHECK(rp_cycle(&l,0xbfe001,1,false,&v)==RP_PROTOCOL && !l.active && v==0x1234abcd);
    p.wrong_tag=false;p.partial=true;
    CHECK(rp_start(&l,io)==RP_TIMEOUT && !l.active);
    p.partial=false;p.timeout=true;
    CHECK(rp_start(&l,io)==RP_TIMEOUT && !l.active);
    p.timeout=false;
    for(unsigned i=1;i<=calls;i++){
        p.bad_mail=i;
        unsigned prev=p.stops;
        CHECK(rp_start(&l,io)==RP_SETUP && p.stops==prev+1 && !l.active);
    }
    p.bad_mail=0;p.no_grant=true;
    CHECK(rp_start(&l,io)==RP_PROTOCOL && !l.active);
    p.no_grant=false;
    CHECK(!rp_start(&l,io));
    CHECK(p.pins.ms==250 && p.pins.ctrl==0x61);
    struct BusGate gate={.mask=7};
    v=0xc028; CHECK(!rp_cycle(&l,0xdff09a,2,true,&v));
    v=0x8008; CHECK(!rp_cycle(&l,0xdff09c,2,true,&v));
    unsigned pins=rio_read(&p.pins,bus_ipl(&p.amiga));
    CHECK(!rio_ipl(&p.pins,pins) && rio_ipl(&p.pins,pins)==2);
    CHECK(gate_line(&gate,p.pins.level) && gate_read(&gate,6,p.pins.level)==47);
    CHECK(rio_ipl(&p.pins,pins^1)==2 && rio_ipl(&p.pins,pins)==2);
    p.pins.reset_low=true;
    CHECK(!rio_ipl(&p.pins,rio_read(&p.pins,2)));
    unsigned saved=p.writes;
    CHECK(rp_cycle(&l,0xdff09c,2,true,&v)==RP_TIMEOUT && saved==p.writes);
    CHECK(!p.pins.out && !(p.dma[6]&2) && !p.rc.reserved && !p.sm);
    CHECK(rp_start(&l,io)==RP_SETUP && p.pins.ms==600 && !p.pins.out);
    p.pins.reset_low=false;p.pins.full=true;
    CHECK(rp_start(&l,io)==RP_SETUP && !p.pins.out);
    p.pins.full=false;p.dma[6]=2;
    CHECK(rp_start(&l,io)==RP_SETUP && p.dma[6]==2 && !p.owns_dma);
    p.dma[6]=0;p.pins.keyboard_ms=40;
    CHECK(!rp_start(&l,io) && p.pins.ms==290 && !p.amiga.intena);
    ring[l.pos]=123;
    CHECK(rp_cycle(&l,0xdff180,2,false,&v)==RP_PROTOCOL);
    CHECK(!rp_start(&l,io));
    p.stall=true;
    unsigned before=p.writes;
    CHECK(rp_cycle(&l,0xdff180,2,true,&v)==RP_TIMEOUT);
    CHECK(rp_cycle(&l,0xdff180,2,true,&v)==RP_OFFLINE && p.writes==before+1);
    p.stall=false;
    CHECK(!rp_start(&l,io));
    p.stop_error=true;
    rp_stop(&l);
    CHECK(l.unsafe && p.rc.reserved && p.owns_dma && rp_start(&l,io)==RP_SETUP);
    return 0;
}
#ifdef RP_NATIVE
#include <stdio.h>
int main(void){
    int rc=rp_test();
    printf("D13 rc=%d\n",rc);
    return !!rc;
}
#endif
#ifdef RP_BARE
void *memset(void *dst,int value,__SIZE_TYPE__ n){
    uint8_t *d=dst;
    while(n--)*d++=value;
    return dst;
}
#endif
#if defined(RP_BARE) || defined(RP_CORE)
void *memcpy(void *dst,const void *src,__SIZE_TYPE__ n){
    uint8_t *d=dst;
    const uint8_t *s=src;
    while(n--)*d++=*s++;
    return dst;
}
#endif
