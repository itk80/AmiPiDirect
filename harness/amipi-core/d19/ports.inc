/* SPDX-License-Identifier: MPL-2.0
 * APWF polling ABI from bcm2712/ppc_ethernet.c, APMN from support_bcm2712.c. */
#include "link.h"
#if defined(D22) && !defined(CM4_RUN)
#include "../d23/irq.h"
static struct RxWake wake;
static int net_wakeup(void){
    struct DirectNet *s=(void*)AT(LINK_PA);
    if(wake.flags && rx_tick(&wake,peek_frame(&s->rx)!=0)){
        __atomic_store_n(&s->wakes,wake.raised,__ATOMIC_RELEASE);
        return 1;
    }
    return 0;
}
#endif
static int move_frame(unsigned va,struct Frame *f,unsigned n,int receive){
    if(n<14 || n>FRAME_SIZE || va<0x1000000 || va>0xffffffffu-(n-1))return 1;
    unsigned split=4096-(va&4095);
    if(split>n)split=n;
    unsigned a=video_translate(va),b=split==n?a:video_translate(va+split);
    if(!a || !b)return 1;
    if(receive){
        memcpy(AT(a),f->data,split);
        if(split<n)memcpy(AT(b),f->data+split,n-split);
    }else{
        memcpy(f->data,AT(a),split);
        if(split<n)memcpy(f->data+split,AT(b),n-split);
    }
    return 0;
}
static unsigned ethernet(unsigned off,unsigned val,int wr){
    static unsigned buf,len,result;
    struct DirectNet *s=(void*)AT(LINK_PA);
    if(!__atomic_load_n(&s->ready,__ATOMIC_ACQUIRE))return 0;
    uint8_t *m=s->mac;
    switch(off){
    case 0:return 0x41505746;
    case 4:return s->enabled?1|(__atomic_load_n(&s->link,__ATOMIC_ACQUIRE)?2:0)|(peek_frame(&s->rx)?16:0):0;
    case 8:return dma32(m);
    case 12:return (unsigned)m[4]<<24|(unsigned)m[5]<<16;
    case 16:if(wr)buf=val;return buf;
    case 20:if(wr)len=val;return len;
    case 24:
        if(!wr)return result;
        result=2;
        if(val==1){
            __atomic_store_n(&s->enabled,1,__ATOMIC_RELEASE);
            say("GEM guest start\n");result=0;
        }else if(s->enabled && val==2){
            struct Frame *f=reserve_frame(&s->tx);
            if(f && !(result=move_frame(buf,f,len,0)))commit_frame(&s->tx,len);
        }else if(s->enabled && val==3){
            struct Frame *f=peek_frame(&s->rx);
            len=0;result=0;
            if(f){
                unsigned n=frame_size(f);
                if(!(result=move_frame(buf,f,n,1)))len=n;
                release_frame(&s->rx);
            }
        }
#ifdef DIRECT_WIFI
        if(s->enabled && val>=RADIO_STATUS && val<=RADIO_REMEMBER){
            struct Frame tmp;
            if(val==RADIO_STATUS){
                result=radio_request(&s->radio,val,tmp.data,WIFI_STATUS_SIZE);
                if(!result)result=move_frame(buf,&tmp,WIFI_STATUS_SIZE,1);
            }else if(val==RADIO_JOIN || val==RADIO_REMEMBER){
                if(len!=WIFI_JOIN_SIZE || move_frame(buf,&tmp,len,0))return result=1;
                result=radio_request(&s->radio,val,tmp.data,len);
                radio_clear(tmp.data,len);
            }else result=radio_request(&s->radio,val,0,0);
        }
#endif
        return result;
#ifdef DIRECT_WIFI
    case 28:return radio_caps(&s->radio) |
#if defined(D22) && !defined(CM4_RUN)
        5;
    case 32:return wr?rx_arm(&wake,val):wake.flags;
#else
        1;
#endif
#elif defined(D22) && !defined(CM4_RUN)
    case 28:return 5;
    case 32:return wr?rx_arm(&wake,val):wake.flags;
#else
    case 28:return 1;
#endif
    default:return 0;
    }
}
#ifdef CM4_RUN
#include "../c2/activity.h"
#endif
static unsigned monitor(unsigned off,unsigned val,int wr){
    static unsigned pos;
    unsigned i=off>>2;
#ifdef DIRECT_DM
    if(i>=40 && i<=43)return dm_access(i,val,wr);
#elif defined(N5) || defined(N6)
    if(i==43)return 2;
#endif
    struct DirectNet *s=(void*)AT(LINK_PA);
#ifdef D22
#ifdef DIRECT_W4
    if(i>=W4_PINS && i<=W4_PHASE)return w4_port(i,val,wr);
    if(w4_busy() && (i==61 || i==62)){
        /* GLRN cannot be accepted until save collection and RELEASE.
           Tell clients before they allocate a ring and wait for Init. */
        if(wr || i==61)return 0;
        return user_host_port(62,0,0)&~1u;
    }
#endif
    if(i==59 || i==60)return gl_display(i,val,wr);
    if(i==61 || i==62){
        unsigned ready=*(volatile unsigned*)AT(0x68201068);
        unsigned result=ready?user_host_port(i,wr,val):0;
#ifdef CM4_MESA
        static unsigned first_probe;
        if(i==62 && !wr && !first_probe){
            first_probe=1;
            say("MESA first probe ");hex(result);put(10);
        }
#endif
        return result;
    }
#endif
    if(wr){if(i==13)pos=val;return 0;}
    if(!i)return 0x41504d4e;
#ifdef CM4_V42
    if(i<8 && __atomic_load_n((unsigned*)AT(0x6823003c),__ATOMIC_ACQUIRE)==0x01000000){
        extern void cm4_monitor(uint32_t *);
        cm4_monitor(s->mon);
    }
#endif
    if(i<8)return __atomic_load_n(&s->mon[i],__ATOMIC_ACQUIRE);
    if(i==8)return GET(cntpct_el0)/GET(cntfrq_el0);
    if(i==9)return __atomic_load_n(&s->link,__ATOMIC_ACQUIRE)|(__atomic_load_n(&s->has_ip,__ATOMIC_ACQUIRE)<<1);
#ifdef CM4_RUN
    struct Activity4 *activity=(void*)AT(ACTIVITY4_PA);
#ifdef CM4_MESA
    if(i==10){
        /* Reading the port itself proves progress on the PPC worker. */
        uint64_t now=GET(cntpct_el0);
        __atomic_store_n(&activity[1].stamp,now,__ATOMIC_RELEASE);
        return status4(activity,now,GET(cntfrq_el0));
    }
#endif
    if(i>=32 && i<40)return __atomic_load_n(activity->aga+i-32,__ATOMIC_ACQUIRE);
    if(i==11)return __atomic_load_n(&activity->cycles,__ATOMIC_ACQUIRE);
#endif
    if(i==12)return *(volatile unsigned*)AT(0x68210000);
    if(i==13){
        unsigned n=*(volatile unsigned*)AT(0x68210000),word=0;
        for(int j=0;j<4;j++)word=word<<8|(pos<n && pos<0xfffc?*(volatile uint8_t*)AT(0x68210004+pos++):0);
        return word;
    }
#ifdef CM4_RUN
    static const char name[64]="AmiPi Direct OS4 CM4";
#else
    static const char name[64]="AmiPi Direct OS4 CM5";
#endif
    if(i>=16 && i<32)return dma32((const uint8_t*)name+4*(i-16));
    if(i==59)return ((struct Video*)AT(0x68100000))->reg[3];
    return 0;
}
