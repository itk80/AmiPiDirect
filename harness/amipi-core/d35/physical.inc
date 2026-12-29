/* SPDX-License-Identifier: MPL-2.0
 * CPU0 owns all PiStorm cycles. Slot 0 is permanent silence.
 * Three other slots are playing, armed and being filled, respectively. */
struct stream35 stereo35;
static struct {
    unsigned state,verified,blocks,left,right,irq,starved,err,dma,peak;
    unsigned fill,play,queued,pos,master,idle;
    uint64_t next,deadline;
} a35;
static bool wr35(unsigned a,unsigned v){
    return allow35(a,v)&&!rp_cycle(&ps,a,2,true,&v);
}
static bool rd35(unsigned a,unsigned *v){return !rp_cycle(&ps,a,2,false,v);}
static bool address35(unsigned slot){
    for(unsigned k=0;k<CH35;k++){
        unsigned r=0xdff0a0+16*k,p=CHIP35+slot*SLOT35+k*FR35;
        if(!wr35(r,p>>16)||!wr35(r+2,p&65535))return false;
    }
    return true;
}
#ifdef D39
static unsigned gain39[4][4],voices39[4];
static bool volume39(unsigned slot){
    for(unsigned k=0;k<4;k++)if(!wr35(0xdff0a8+16*k,gain39[slot][k]))return false;
    return true;
}
#endif
static bool stop35(void){
#ifdef D39
    if(!volume39(0))return false;
#endif
    return wr35(0xdff096,a35.master?DMA35:(0x200|DMA35))&&wr35(0xdff0a8,0)&&
        wr35(0xdff0b8,0)&&wr35(0xdff09c,IRQ35);
}
static void fault35(unsigned code){
    if(a35.state==3 && ps.active)(void)stop35();
    a35.err=code;a35.state=4;
}
static void poll35(uint64_t t){
    if(!ps.active || simulated || a35.state==4)return;
    struct stream35 *s=&stereo35;
    unsigned v;
    if(!a35.state){
        if(!rd35(0xdff002,&v)||(v&0x0f)){fault35(1);return;}
        a35.master=v&0x200;
        if(!rd35(0xdff01c,&v)||(v&IRQ35)){fault35(2);return;}
        a35.state=1;
    }
    if(a35.state==1){
        /* Test all words in two passes, then clear the reserved area. */
        for(unsigned i=0;i<8;i++){
            unsigned off=a35.pos%(4*SLOT35),addr=CHIP35+off,pattern=0xa55a^off;
            if(a35.pos<4*SLOT35){
                if(!wr35(addr,pattern)){fault35(3);return;}
            }else{
                if(!rd35(addr,&v)||v!=pattern||!wr35(addr,0)){fault35(4);return;}
                a35.verified+=2;
            }
            if((a35.pos+=2)==8*SLOT35){
                a35.pos=0;a35.state=2;break;
            }
        }
        return;
    }
    if(a35.state==3 && t>=a35.next){
        a35.next=t+freq/4000;
        if(!rd35(0xdff01e,&v)){fault35(5);return;}
        if((v&IRQ35)==IRQ35){
            a35.irq++;
            a35.play=a35.queued;
#ifdef D39
            if(!volume39(a35.play)){fault35(13);return;}
#endif
            a35.queued=a35.pos==SLOT35?a35.fill:0;
            if(a35.queued){a35.fill=0;a35.pos=0;a35.idle=0;}
            else if(!a35.fill)a35.idle++;
            else a35.starved++;
            if(!wr35(0xdff09c,IRQ35)||!address35(a35.queued)){fault35(6);return;}
            if(a35.idle>=3){
                if(!stop35()){fault35(7);return;}
                a35.state=2;a35.idle=0;
            }
            a35.deadline=t+freq/20;
        }else if(t>a35.deadline){fault35(8);return;}
    }
    if(a35.pos==SLOT35)return;
    unsigned tail=__atomic_load_n(&s->out,__ATOMIC_RELAXED),depth=__atomic_load_n(&s->in,__ATOMIC_ACQUIRE)-tail;
    if(!depth)return;
    if(depth>a35.peak)a35.peak=depth;
    struct frame35 *b=&s->q[tail%N35];
    if(!a35.fill){
        if(!a35.queued && a35.state==2 && !b->signal){
            __atomic_store_n(&s->out,tail+1,__ATOMIC_RELEASE);return;
        }
        /* Keep a block of headroom after the first (immediate) IRQ. */
        if(a35.state==2 && !a35.queued && depth<3)return;
        unsigned j=1;
        while(j==a35.play||j==a35.queued)j++;
        a35.fill=j;
    }
#ifdef D41
    /* Slot zero may contain guest data while idle. Clear it before arming DMA. */
    static unsigned clear41;
    if(a35.state==2 && !a35.queued && !a35.pos){
        for(unsigned j=0;j<8;j++,clear41+=2)
            if(!wr35(CHIP35+clear41,0)){fault35(15);return;}
        if(clear41<SLOT35)return;
        clear41=0;
    }
#endif
    for(unsigned i=0;i<8;i++){
        unsigned o=a35.pos;
#ifdef D39
        unsigned k=o/FR35,g=b->gain[k];
        int16_t *p=&b->side[k][o%FR35];
        unsigned value=g?((unsigned)(uint8_t)(p[0]/(int)g)<<8)|(uint8_t)(p[1]/(int)g):0;
        if(!wr35(CHIP35+a35.fill*SLOT35+o,value)){fault35(9);return;}
#else
        uint8_t *p=&b->side[o/FR35][o%FR35];
        if(!wr35(CHIP35+a35.fill*SLOT35+o,(p[0]<<8)|p[1])){fault35(9);return;}
#endif
        a35.pos+=2;
    }
    if(a35.pos<SLOT35)return;
    a35.blocks++;
#ifdef D39
    for(unsigned k=0;k<4;k++){
        gain39[a35.fill][k]=b->gain[k];
        voices39[k]+=(b->signal>>k)&1;
    }
    a35.left+=!!(b->signal&9);a35.right+=!!(b->signal&6);
#else
    a35.left+=b->signal&1;a35.right+=(b->signal>>1)&1;
#endif
    __atomic_store_n(&s->out,tail+1,__ATOMIC_RELEASE);
    if(a35.state==2){
        /* Prepare both initial slots BEFORE enabling DMA. */
        if(!a35.queued){
            a35.queued=a35.fill;a35.fill=0;a35.pos=0;
            return;
        }
        if(!address35(a35.queued)){fault35(10);return;}
        for(unsigned r=0xdff0a0;r<0xdff0a0+16*CH35;r+=16)
            if(!wr35(r+4,FR35/2)||!wr35(r+6,PER35)||!wr35(r+8,32)){
                fault35(11);return;
            }
#ifdef D39
        if(!volume39(a35.queued)){fault35(14);return;}
#endif
        a35.state=3;
        a35.deadline=t+freq/20;
        if(!wr35(0xdff09c,IRQ35)||!wr35(0xdff096,(0x8200|DMA35))||
           !rd35(0xdff002,&a35.dma)||(a35.dma&(0x200|DMA35))!=(0x200|DMA35))fault35(12);
    }
}
void stats35(unsigned *p){
    p[0]=a35.state;p[1]=a35.verified;p[2]=a35.blocks;p[3]=a35.left;
    p[4]=a35.right;p[5]=a35.irq;p[6]=a35.starved;p[7]=a35.err;
    p[8]=a35.dma;p[9]=a35.peak;
    p[10]=__atomic_load_n(&stereo35.drop,__ATOMIC_RELAXED);
}
