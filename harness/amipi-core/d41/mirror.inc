/* SPDX-License-Identifier: MPL-2.0
 * D41. CPU0 alone schedules all PS32 word cycles. First visit starts
 * at the audio pool so even temporarily loaned words are checked. */
enum { SIZE41=0x200000, AUDIO41=4*SLOT35 };
static struct {
    unsigned checked,bad,expected,actual,retired,audio,video,verified,index;
    uint64_t manual[96];
    uint64_t deadline,start;
} full41;

static bool audio41(void){
    return a35.state==3 || a35.fill || a35.queued;
}
static bool store41(unsigned a,unsigned v,bool check){
    unsigned got=0;
    if((a&1)||a>=SIZE41||(ram35(a)&&audio41())||(ram40(a)&&splash40.live))return false;
    if(rp_cycle(&ps,a,2,true,&v))return false;
    if(check){
        if(!rd35(a,&got)||got!=v){
            full41.bad=a;full41.expected=v;full41.actual=got;
            return false;
        }
        full41.checked+=2;
    }
    last40[a/2]=v;
    mirror40.pushed+=2;
    return true;
}
static unsigned guest41(unsigned a){
    uint16_t *p=(uint16_t *)(chip39+a);
    return __builtin_bswap16(__atomic_load_n(p,__ATOMIC_ACQUIRE));
}
static bool sweep41(unsigned budget,uint64_t t){
    /* Video is lent to Copper only after the entire initial readback.
       A guest write retires both lists before we allow raw data there. */
    for(unsigned j=0;j<512 && budget;j++){
        bool first=!mirror40.passes;
        unsigned a=(mirror40.cursor+CHIP35)&(SIZE41-1);
        if(ram35(a)&&audio41()){
            if(first)return true;
            mirror40.cursor=AUDIO41; /* cursor zero at the start of the pool */
            continue;
        }
        if((mirror40.cursor+=2)==SIZE41){
            mirror40.cursor=0;mirror40.passes++;
        }
        if(mirror40.bound&&a>=BASE39&&a<BASE39+MAX39)continue;
        unsigned v=guest41(a);
        bool force=false;
        if(a>=BASE39 && a<LIMIT39){
            uint64_t *until=&full41.manual[(a-BASE39)/MAX39];
            if(*until){
                if(t<*until)continue;
                if(*until!=1 && !(a&(MAX39-1)))*until=1;
                force=*until==1;
                if(force && (a&(MAX39-1))==MAX39-2)*until=0;
            }
        }
        if(!first && !force && v==last40[a/2])continue;
        if(ram40(a)&&splash40.live){
            unsigned dma;
            if(!display40(0xdff096,0x180)||!rd35(0xdff002,&dma)||(dma&0x180))return false;
            splash40.live=0;full41.retired=1;full41.video=END40-LIST40;
            return true;
        }
        if(!store41(a,v,first))return false;
        budget--;
        if(first && mirror40.passes)return true;
    }
    return true;
}
static bool restore41(unsigned *left,unsigned base,unsigned size,unsigned n){
    while(*left && n--){
        unsigned a=base+size-*left;
        if(!store41(a,guest41(a),false))return false;
        *left-=2;
    }
    return true;
}
/* Compare a live allocation with real memory. No guest pointer is written. */
static void compare41(struct bus39 *s,uint64_t t){
    unsigned a=__builtin_bswap32(s->guest);
    if(a<4096||a>SIZE41-MAX39||(a&1)){finish39(RANGE39);return;}
    if(!full41.index)full41.deadline=t+freq/2;
    if(t>=full41.deadline){full41.index=0;finish39(TIME39);return;}
    for(unsigned i=0;i<4;i++){
        unsigned p=a+full41.index,v;
        if(!rd35(p,&v)){full41.index=0;finish39(IO39);return;}
        if(v!=guest41(p)){full41.index=0;finish39(IO39);return;}
        if((full41.index+=2)==MAX39){
            full41.index=0;full41.verified+=MAX39;finish39(OK39);return;
        }
    }
}
