/* SPDX-License-Identifier: MPL-2.0
 * D13: independent packet decoder. All endpoints are RAM, no MMIO. */
#include "rp_regs.h"
#include "rp_board.h"
#define RING_PA 0x3e020000u
#include "classic_bus.h"

struct peer {
    struct ClassicBus amiga;
    struct rp_board rc;
    struct rp_gpio pins;
    uint64_t now;
    uint8_t *chip;
    unsigned lose_after_write;
    struct rp_regs regs;
    uint8_t mbox[256];
    unsigned dma[192],event,reply;
    bool owns_dma,push1,no_grant,stop_error;
    unsigned stage,sm,next,mail_count,status_count,stops,writes,bad_mail;
    bool timeout,wrong_tag,stall,partial;
};
static uint32_t ring[RP_WORDS];
static unsigned le(const uint8_t *p){
    return p[0]+256u*p[1]+65536u*p[2]+16777216u*p[3];
}
static bool decode(void *,uint8_t *,unsigned);
static uint32_t rd(void *ctx,unsigned a){
    struct peer *p=ctx;
    if(a==0x800c)return p->event;
    if(a>=0x40ff00 && a<0x410000)return le(p->mbox+(a-0x40ff00));
    if(a>=0x188000 && a<0x188300)return p->dma[(a-0x188000)/4];
    return 0;
}
static void wr(void *ctx,unsigned a,uint32_t val){
    struct peer *p=ctx;
    if(a==0xb00c)p->event=0;
    if(a>=0x40ff00 && a<0x410000){
        for(unsigned i=0;i<4;i++)p->mbox[a-0x40ff00+i]=val>>(8*i);
    }
    if(a>=0x188000 && a<0x188300)p->dma[(a-0x188000)/4]=val;
    if(a==0xa008 && val==1){
        if(!decode(p,p->mbox,p->reply))return;
        p->event=1;
    }
}
static bool mail(void *ctx,uint8_t *b,unsigned n){
    struct peer *p=ctx;
    p->reply=n;
    return rp_mailbox(&p->regs,b,n);
}
static bool connected(const struct peer *p){
    return p->stage==5 && p->owns_dma && (p->dma[6]&2) && p->rc.mapped &&
        (p->rc.status&48)==48 && rio_ready(&p->pins) && !p->no_grant;
}
static bool stage(void *ctx,enum rp_stage s){
    struct peer *p=ctx;
    if(s==QUIESCE){p->pins.out=p->pins.ctrl=p->sm=0;p->pins.oe=SPLIT_EN;
        p->stops++;p->stage=0;p->push1=false;
        if(p->owns_dma && !p->stop_error){p->dma[6]&=~2u;p->owns_dma=false;}
        if(!p->stop_error)p->rc.reserved=p->rc.mapped=false;
        return !p->stop_error;}
    if(s==FENCE)return connected(p) && !p->stall && !p->pins.busy;
    if(p->stage!=s)return false;
    if(s==HOLD){
        p->sm=p->next=p->mail_count=p->status_count=0;
        if(!rp_attach(&p->rc,RING_PA,sizeof ring))return false;
        p->pins.ms=p->pins.out=p->pins.level=0;
        p->pins.oe=SPLIT_EN;p->pins.prev=8;
    }
    if(s==ARM_RX){
        if(p->sm!=3 || !rp_dma_arm(&p->regs,RING_PA))return false;
        p->owns_dma=true;
        if(
           rd(p,0x188200)!=0x40178014 || rd(p,0x188204)!=192 ||
           rd(p,0x188208)!=RING_PA || rd(p,0x18820c)!=16 ||
           rd(p,0x188210)!=4095 || rd(p,0x188220)!=949)return false;
    }
    if(s==RELEASE){
        if(p->sm!=4 || !rio_release(&p->pins))return false;
        bus_reset(&p->amiga,p->now);
    }
    p->stage++;
    return true;
}
static bool decode(void *ctx,uint8_t *b,unsigned n){
    struct peer *p=ctx;
    unsigned len=le(b)&65535,op=le(b)>>16;
    if(++p->mail_count==p->bad_mail)return false;
    if(op==1){
        if(p->stage!=2||len||n!=20)return false;
    }else if(op==2){
        if(len!=4||n!=8||le(b+4)!=0x50494f20)return false;
    }else if(op<3||op>=41||n!=4||p->stage<3)return false;
    unsigned result=0;
    switch(op){
    case 4:
        if(len!=68)return false;
        if(le(b+4)==10){
            if(le(b+8)!=0x300390a0||le(b+24)!=0xb3426008)return false;
        }else if(le(b+4)==0xa0004 && le(b+8)==0x40082006)result=10;
        else return false;
        break;
    case 7:if(len!=2||b[4]!=3)return false;break;
    case 24:if(len!=2||b[4]<7||b[4]>23)return false;break;
    case 25:if(len!=4||b[6]!=7)return false;break;
    case 15:
        if(len!=12||le(b+4)||le(b+8)!=128||le(b+12)!=0xff80)return false;
        p->pins.out=128;break;
    case 16:
        if(len!=12 || !(p->pins.out&128))return false;
        if(!le(b+4) && le(b+8)==0xff80 && le(b+12)==0xff88)p->pins.oe|=0xff80;
        else if(le(b+4)!=1 || le(b+8) || le(b+12)!=0xff0040)return false;
        break;
    case 10:
        if(len!=20)return false;
        if(le(b+4)==0 && le(b+8)==98304 && le(b+20)==0x20801c08)p->sm|=1;
        else if(le(b+4)==655361 && le(b+8)==65536 && le(b+16)==0x800d0000)p->sm|=2;
        else return false;
        break;
    case 13:if(len!=2)return false;break;
    case 23:
        if(p->stage!=4 || len!=8 || le(b+4)!=1 || le(b+8)!=0x80000001u)return false;
        p->push1=true;break;
    case 17:
        if(!p->push1)return false;
        if(len!=4||p->stage!=4||le(b+4)!=65539)return false;
        p->sm=4;break;
    case 1:case 2:break;
    default:return false;
    }
    for(unsigned i=0;i<4+n;i++)b[i]=0;
    b[0]=n;b[4]=result;
    if(op==2){b[4]=3;b[8]=38;}
    return true;
}
static void push(struct peer *p,unsigned word){
    uint8_t *out=(void*)(ring+p->next);
    for(unsigned i=0;i<4;i++)out[i]=word>>(8*i);
    p->next=(p->next+1)%4096;
    if(!p->timeout)wr(p,0x188208,RING_PA+p->next*4);
}
static bool peer_cycle(struct peer *p,unsigned a,unsigned width,bool write,unsigned *v){
    if(!connected(p))return false;
    if(a>=0x200000)return bus_cycle(&p->amiga,p->now,a,width,write,v);
    if(!p->chip || (width!=1 && width!=2 && width!=4) || a>0x200000-width)return false;
    if(!write)*v=0;
    for(unsigned i=0;i<width;i++){
        if(write)p->chip[a+i]=*v>>(8*(width-1-i));
        else *v=(*v<<8)|p->chip[a+i];
    }
    return true;
}
static bool send(void *ctx,const uint32_t *words,unsigned count){
    struct peer *p=ctx;
    if(p->stage!=5 || !rio_ready(&p->pins) || !p->owns_dma || !p->rc.mapped)return false;
    unsigned cmd=words[0],op=cmd>>28,v=0,seq=cmd>>24&15,width;
    if(count==2){
        if(op)return false;
        width=(cmd>>24)+1;v=words[1];p->writes++;
        if(!peer_cycle(p,cmd&0xffffff,width,true,&v))return false;
        if(p->lose_after_write && p->writes==p->lose_after_write)p->rc.status=0;
        return true;
    }
    if(count!=1)return false;
    if(op==3){
        if(cmd!=0x30010001+p->status_count++)return false;
        seq=cmd&15;v=p->no_grant?0x50530000:0x50530001; width=4; /* synthetic signature */
    }else{
        width=op==1?1:op==12?2:op==14?4:0;
        if(!peer_cycle(p,cmd&0xffffff,width,false,&v))return false;
    }
    if(p->wrong_tag)seq^=1;
    push(p,(seq<<17)|(v&65535));
    if(width==4 && !p->partial)push(p,0x80010000|(seq<<17)|(v>>16));
    return true;
}
static bool poll(void *ctx,unsigned next){
    struct peer *p=ctx;
    return rp_dma_wait(&p->regs,RING_PA,next);
}
