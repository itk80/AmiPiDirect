/* SPDX-License-Identifier: MPL-2.0
 * CPU0 is the only bus master. OS4 owns the identity window. A cooperating
 * driver can lend its first physical page to a duplex MEMF_CHIP transfer.
 * Always release before freeing. Never import unowned physical memory. */
#include "splash.inc"
#ifdef TEST39
static uint16_t last40[0x100000];
#else
/* Private scratch between USB control and the loader, initialized by first pass. */
#define last40 ((uint16_t *)0x68700000ul)
#define chip39 ((uint8_t *)0x4c000000ul)
#endif
static struct {
    unsigned passes,pushed,bound,scans,exported,imported,races,released,expired,errors;
    unsigned cursor,pos,initial,restore;
    uint64_t expiry,next;
    uint16_t local[MAX39/2];
} mirror40;

#ifdef D41
#include "../d41/mirror.inc"
#endif
static void detach40(void){
    mirror40.bound=0;
#ifndef D41
    mirror40.cursor=0;
#endif
    mirror40.restore=MAX39;
    mirror40.released++;
}
static void service40(uint64_t t){
    struct bus39 *s=WIRE39;
    if(simulated||!ps.active)return;
    if(mirror40.bound && t>=mirror40.expiry){
        detach40();mirror40.expired++;
    }
#ifdef D41
    if(audio41())full41.audio=AUDIO41;
#endif
    if(getstate39(s)==1){
#ifdef D41
        if(!mirror40.passes||mirror40.errors){finish39(BUSY39);return;}
        if(s->op==CHECK41){compare41(s,t);return;}
        if(s->op==SEND39 && !mirror40.bound && !io39.phase){
            unsigned off=__builtin_bswap32(s->offset),n=__builtin_bswap32(s->size);
            if(range39(off,n)){
                full41.manual[off/MAX39]=t+freq;
                full41.manual[(off+n-1)/MAX39]=t+freq;
            }
        }
#endif
        if(s->op==BIND40||s->op==RELEASE40){
            unsigned addr=__builtin_bswap32(s->guest);
            if(s->op==RELEASE40){
                if(mirror40.bound && mirror40.bound!=addr){finish39(BUSY39);return;}
                if(mirror40.bound)detach40();
            }else{
                if(mirror40.bound||io39.owned!=1||mirror40.errors){finish39(BUSY39);return;}
                if(addr<4096||addr>0x200000-MAX39||(addr&1)){finish39(RANGE39);return;}
                mirror40.bound=addr;mirror40.initial=1;mirror40.pos=0;
                mirror40.expiry=t+5*freq;
            }
            finish39(OK39);return;
        }
        poll39(t);
        return;
    }
    if(!io39.owned){poll39(t);return;}
    if(io39.owned!=1||mirror40.errors||a35.state==4||(a35.fill && a35.pos<SLOT35))return;
    /* A few cycles per poll. Only the leased page incurs physical reads.
       The first pass of each lease always exports before reading back. */
#ifdef D41
    /* Give the early OS4 boot and network setup their own time slot. */
    if(!full41.start)full41.start=t+freq*4;
    if(t<full41.start)return;
    if(mirror40.passes && !full41.retired && !splash40.live && !splash40.err && !mirror40.bound){
        paint40(t);return;
    }
#else
    if(!splash40.live && !splash40.err && !mirror40.bound){paint40(t);return;}
#endif
    unsigned budget=4;
    if(mirror40.bound && t>=mirror40.next){
        for(unsigned j=0;j<2;j++){
            unsigned i=mirror40.pos;
            uint16_t *p=(uint16_t *)(chip39+mirror40.bound+i);
            uint16_t raw=__atomic_load_n(p,__ATOMIC_ACQUIRE);
            unsigned v=__builtin_bswap16(raw),old=mirror40.local[i/2];
            if(mirror40.initial||v!=old){
                if(rp_cycle(&ps,BASE39+i,2,true,&v))goto failed;
                mirror40.exported+=2;
            }else{
                if(!rd35(BASE39+i,&v))goto failed;
                if(v!=old){
                    if(__atomic_compare_exchange_n(p,&raw,__builtin_bswap16((uint16_t)v),
                            false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))mirror40.imported+=2;
                    else mirror40.races++;
                }
            }
            mirror40.local[i/2]=v;
            if((mirror40.pos+=2)==MAX39){
                mirror40.pos=0;mirror40.initial=0;mirror40.scans++;
                mirror40.next=t+freq/500;
            }
        }
        budget-=2;
    }
#ifdef D41
    if(!mirror40.bound && mirror40.restore){
        if(!restore41(&mirror40.restore,BASE39,MAX39,budget))goto failed;
    }else if(full41.audio && !audio41() && mirror40.passes){
        if(!restore41(&full41.audio,CHIP35,AUDIO41,budget))goto failed;
    }else if(full41.video){
        if(!restore41(&full41.video,LIST40,END40-LIST40,budget))goto failed;
    }else if(!sweep41(budget,t))goto failed;
#else
    for(unsigned j=0;j<256&&budget;j++){
        unsigned off=mirror40.cursor;
        if(off==MAX39)mirror40.restore=0;
        bool initial=!mirror40.passes;
        if((mirror40.cursor+=2)==LIMIT39-BASE39){
            mirror40.cursor=0;mirror40.passes++;
        }
        if(off<MAX39 && mirror40.bound)continue;
        uint16_t *p=(uint16_t *)(chip39+BASE39+off);
        unsigned v=__builtin_bswap16(__atomic_load_n(p,__ATOMIC_ACQUIRE));
        if(!initial && off>=mirror40.restore &&
           v==last40[off/2])continue;
        if(rp_cycle(&ps,BASE39+off,2,true,&v))goto failed;
        last40[off/2]=v;mirror40.pushed+=2;budget--;
    }
#endif
    return;
failed:
    mirror40.errors++;
    if(mirror40.bound)detach40();
}
void stats40(unsigned *p){
    p[0]=mirror40.passes;p[1]=mirror40.pushed;p[2]=mirror40.bound;
    p[3]=mirror40.scans;p[4]=mirror40.exported;p[5]=mirror40.imported;
    p[6]=mirror40.races;p[7]=mirror40.released;p[8]=mirror40.expired;p[9]=mirror40.errors;
    p[10]=splash40.verified;p[11]=splash40.live;p[12]=splash40.err;
#ifdef D41
    p[13]=full41.checked;p[14]=full41.bad;p[15]=full41.expected;p[16]=full41.actual;
    p[17]=full41.retired;p[18]=full41.audio;p[19]=full41.video;p[20]=full41.verified;
#endif
}
