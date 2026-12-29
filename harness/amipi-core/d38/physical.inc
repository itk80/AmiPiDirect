/* SPDX-License-Identifier: MPL-2.0 */
struct image38 screen38;
static uint16_t shadow38[WORDS38];
enum phase38 { CLAIM38, PATTERN38, PROBE38, COPY38, WAIT38, VERIFY38, LISTS38,
               PALETTE38, ENABLE38, FIELD38, IDLE38, DELTA38, OFF38 };
static struct {
    unsigned phase,error,checked,blits,fields,flips,updates,words,colors,lastline,active,dmaread;
    unsigned prior,irqenable;
    unsigned i,target,changed,live,owned;
    uint64_t deadline,next,selected;
} ag38;
static bool put38(unsigned a,unsigned v){
    return allow38(a,v)&&!rp_cycle(&ps,a,2,true,&v);
}
static bool reg38(unsigned r,unsigned v){return put38(0xdff000+r,v);}
static void fail38(unsigned e){
    ag38.error=e;
    if(ag38.owned&&ps.active){
        (void)reg38(0x96,0x1c0);
        (void)reg38(0x100,0x201);
    }
    ag38.phase=OFF38;
}
static void phase38(unsigned phase){ag38.i=0;ag38.phase=phase;}
static bool copy38(unsigned page){
    return reg38(0x9c,64)&&reg38(0x40,0x9f0)&&reg38(0x42,0)&&
        reg38(0x44,65535)&&reg38(0x46,65535)&&reg38(0x64,0)&&reg38(0x66,0)&&
        reg38(0x50,SRC38>>16)&&reg38(0x52,PIX38)&&reg38(0x54,24+page)&&
        reg38(0x56,PIX38)&&reg38(0x58,SIZE38);
}
static bool select38(unsigned bank,uint64_t t){
    if(!reg38(0x80,24+bank)||!reg38(0x9c,16))return false;
    ag38.selected=t;ag38.deadline=t+freq/4;phase38(FIELD38);
    return true;
}
static void poll38(uint64_t t){
    if(simulated||!ps.active||ag38.phase==OFF38)return;
    unsigned v;
    /* Observe COPER at the end of the field even when the image is static. */
    if(ag38.live && t>=ag38.next){
        ag38.next=t+freq/2000;
        if(!rd35(0xdff01e,&v)){fail38(10);return;}
        if(v&16){
            if(!rd35(0xdff006,&v)||!reg38(0x9c,16)){fail38(11);return;}
            ag38.fields++;ag38.lastline=v>>8;
            unsigned mark=ag38.target?232:190;
            if(ag38.phase==FIELD38 && t-ag38.selected>freq/40 &&
               ag38.lastline>=mark && ag38.lastline<=mark+20){
                ag38.active=ag38.target;ag38.flips++;
                phase38(IDLE38);
            }
        }
    }
    switch(ag38.phase){
    case CLAIM38:
        if(a35.state!=2)return;
        /* Cold PS32 takeover. Kickstart can leave display and disk DMA
         * enabled. Only take the four video enables and COPER/BLIT. */
        if(!rd35(0xdff002,&ag38.prior)||(ag38.prior&0x400f)||
           !rd35(0xdff01c,&ag38.irqenable)||
           !reg38(0x96,0x1e0)||!reg38(0x9a,0x50)||
           !rd35(0xdff002,&v)||(v&0x41ef)||((v^ag38.prior)&0x210)||
           !rd35(0xdff01c,&v)||(v&0x50)){
            fail38(1);return;
        }
        if(!reg38(0x96,0x8240)){fail38(2);return;}
        ag38.owned=1;
        a35.master=0x200; /* Audio stop must preserve the video DMA master. */
        phase38(PATTERN38);return;
    case PATTERN38:case PROBE38:case VERIFY38:
        for(unsigned n=0;n<8;n++){
            unsigned i=ag38.i++,offset=PIX38+i*2;
            if(ag38.phase==PATTERN38){
                shadow38[i]=(i*40503u)^0xa55au;
                if(!put38(SRC38+offset,shadow38[i])){fail38(3);return;}
            }else{
                unsigned base=ag38.phase==PROBE38?SRC38:BASE38+PAGE38*ag38.target;
                if(!rd35(base+offset,&v)||v!=shadow38[i]){fail38(4);return;}
                ag38.checked+=2;
            }
        }
        if(ag38.i==WORDS38){
            if(ag38.phase==PATTERN38)phase38(PROBE38);
            else if(ag38.phase==VERIFY38 && ag38.target==1)phase38(LISTS38);
            else {ag38.target=ag38.phase==VERIFY38;phase38(COPY38);}
        }
        return;
    case COPY38:
        if(!copy38(ag38.target)){fail38(5);return;}
        ag38.deadline=t+freq/10;phase38(WAIT38);return;
    case WAIT38:
        if(t>ag38.deadline){fail38(6);return;}
        if(!rd35(0xdff01e,&v)){fail38(7);return;}
        if(!(v&64))return;
        if(!rd35(0xdff002,&v)||!rd35(0xdff002,&v)){fail38(7);return;}
        if(v&0x4000)return;
        if(!reg38(0x9c,64)){fail38(7);return;}
        ag38.blits++;
        if(!ag38.live && ag38.checked<192000){phase38(VERIFY38);return;}
        if(!ag38.live)phase38(ENABLE38);
        else if(!select38(ag38.target,t))fail38(8);
        return;
    case LISTS38:
        for(unsigned n=0;n<4;n++){
            unsigned bank=ag38.i/LIST38,j=ag38.i++%LIST38;
            unsigned a=BASE38+PAGE38*bank+j*2,w=list38(bank,j);
            if(!put38(a,w)||!rd35(a,&v)||v!=w){fail38(9);return;}
        }
        if(ag38.i==2*LIST38){
            if(!reg38(0x100,0x201)||!reg38(0x104,0x24)){fail38(12);return;}
            phase38(PALETTE38);
        }
        return;
    case PALETTE38:
        for(unsigned n=0;n<4;n++){
            unsigned i=ag38.i++,idx=i&255,lo=(i>>8)&1,r=0x180+2*(idx&31);
            if((!(i&511)&&!reg38(0x104,i?0x124:0x24)) ||
               (!(idx&31)&&!reg38(0x106,0xc40|(lo<<9)|((idx>>5)<<13)))){
                fail38(13);return;
            }
            unsigned c=color38(idx,lo);
            if(i<512){
                if(!reg38(r,c)){fail38(13);return;}
            }else{
                if(!rd35(0xdff000+r,&v)||(v&4095)!=c){fail38(14);return;}
                ag38.colors++;
            }
        }
        if(ag38.i==1024){
            if(!reg38(0x104,0x24)||!reg38(0x106,0xc00)){fail38(13);return;}
            phase38(IDLE38);
        }
        return;
    case ENABLE38:
        if(!reg38(0x1fc,1)||!reg38(0x8e,0x2c81)||!reg38(0x90,0xf4c1)||
           !reg38(0x92,0x38)||!reg38(0x94,0xc8)||!reg38(0x102,0)||
           !reg38(0x108,0)||!reg38(0x10a,0)||!reg38(0x82,0)||
           !select38(ag38.target,t)||!reg38(0x88,0)||!reg38(0x100,0x211)||
           !reg38(0x96,0x8380)||!rd35(0xdff002,&ag38.dmaread)||
           (ag38.dmaread&0x3c0)!=0x3c0){fail38(15);return;}
        ag38.live=1;return;
    case FIELD38:
        if(t>ag38.deadline)fail38(16);
        return;
    case IDLE38:
        if(!__atomic_load_n(&screen38.ready,__ATOMIC_ACQUIRE))return;
        ag38.changed=0;phase38(DELTA38);return;
    case DELTA38:
        for(unsigned n=0,budget=8;n<512&&budget&&ag38.i<WORDS38;n++){
            unsigned i=ag38.i++,w=screen38.data[i];
            if(shadow38[i]==w)continue;
            if(!put38(SRC38+PIX38+2*i,w)){fail38(17);return;}
            shadow38[i]=w;ag38.words++;ag38.changed=1;budget--;
        }
        if(ag38.i==WORDS38){
            __atomic_store_n(&screen38.ready,0,__ATOMIC_RELEASE);
            ag38.updates++;
            if(!ag38.changed&&ag38.live){phase38(IDLE38);return;}
            ag38.target=ag38.active^1;phase38(COPY38);
        }
        return;
    }
}
void stats38(unsigned *p){
    p[0]=ag38.phase;p[1]=ag38.error;p[2]=ag38.checked;p[3]=ag38.blits;
    p[4]=ag38.fields;p[5]=ag38.flips;p[6]=ag38.updates;p[7]=ag38.words;
    p[8]=ag38.colors;p[9]=ag38.lastline;p[10]=ag38.active;p[11]=ag38.dmaread;
    p[12]=ag38.prior;p[13]=ag38.irqenable;
}
