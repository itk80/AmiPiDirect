/* SPDX-License-Identifier: MPL-2.0
 * APWF polling ABI from bcm2712/ppc_ethernet.c, APMN from support_bcm2712.c. */
#include "link.h"
#ifdef D22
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
        return result;
#ifdef D22
    case 28:return 5;
    case 32:return wr?rx_arm(&wake,val):wake.flags;
#else
    case 28:return 1;
#endif
    default:return 0;
    }
}
static unsigned monitor(unsigned off,unsigned val,int wr){
    static unsigned pos;
    unsigned i=off>>2;
    struct DirectNet *s=(void*)AT(LINK_PA);
#ifdef D22
    if(i==59 || i==60)return gl_display(i,val,wr);
    if((i==61 || i==62) && *(volatile unsigned*)AT(0x68201068))
        return user_host_port(i,wr,val);
#endif
    if(wr){if(i==13)pos=val;return 0;}
    if(!i)return 0x41504d4e;
    if(i<8)return __atomic_load_n(&s->mon[i],__ATOMIC_ACQUIRE);
    if(i==8)return GET(cntpct_el0)/GET(cntfrq_el0);
    if(i==9)return __atomic_load_n(&s->link,__ATOMIC_ACQUIRE)|(__atomic_load_n(&s->has_ip,__ATOMIC_ACQUIRE)<<1);
    if(i==12)return *(volatile unsigned*)AT(0x68210000);
    if(i==13){
        unsigned n=*(volatile unsigned*)AT(0x68210000),word=0;
        for(int j=0;j<4;j++)word=word<<8|(pos<n && pos<0xfffc?*(volatile uint8_t*)AT(0x68210004+pos++):0);
        return word;
    }
    static const char name[64]="AmiPi Direct OS4 CM5";
    if(i>=16 && i<32)return dma32((const uint8_t*)name+4*(i-16));
    if(i==59)return ((struct Video*)AT(0x68100000))->reg[3];
    return 0;
}
