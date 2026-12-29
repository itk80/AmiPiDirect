/* SPDX-License-Identifier: MPL-2.0
 * Bounded, single-owner Chip RAM and Gayle PIO. A1200 task file spacing
 * checked against AROS 051ad1b5 arch/m68k-amiga/devs/ata/ata_amiga.c.
 * Only master ATA, 512-byte sectors, LBA28. Never accepts raw commands. */
#ifndef TEST39
#define WIRE39 ((struct bus39 *)(uintptr_t)BUS39_PA)
#endif
static struct {
    unsigned phase,owned,prior,status,irq,mask,op,off,n,i,capacity,swap;
    unsigned sends,reads,ids,sectors,errors,last;
    uint64_t deadline,next;
} io39;
static bool byte39(unsigned a,unsigned *v){return !rp_cycle(&ps,a,1,false,v);}
static bool out39(unsigned reg,unsigned v){
    return ata39write(ATA39+reg,v)&&!rp_cycle(&ps,ATA39+reg,1,true,&v);
}
static void finish39(unsigned rc){
    struct bus39 *s=WIRE39;
    io39.phase=0;io39.last=rc;
    if(rc && rc!=ABSENT39)io39.errors++;
    s->rc=rc;
    state39(s,2);
}
static unsigned leword39(const uint8_t *d,unsigned i){
    return d[2*i]|((unsigned)d[2*i+1]<<8);
}
static void poll39(uint64_t t){
    struct bus39 *s=WIRE39;
    unsigned v;
    if(simulated||!ps.active)return;
    if(!io39.owned){
        if(io39.owned==0 && a35.state!=2)return;
        /* Retire stale Kickstart video before using the physical Chip pool.
         * Do not change disk/audio enables or the global DMA master. */
        if(!rd35(0xdff002,&io39.prior)||(io39.prior&0x4000)||
           !wr35(0xdff096,0x1e0)||!rd35(0xdff002,&v)||(v&0x1e0)||
           ((v^io39.prior)&0x21f)){
            io39.owned=2;return;
        }
        io39.owned=1;
        if(!byte39(0xda9000,&io39.irq)||!byte39(0xdaa000,&io39.mask)||
           !byte39(ATA39+28,&io39.status))io39.owned=2;
        return;
    }
    if(getstate39(s)!=1)return;
    if(io39.owned!=1){finish39(IO39);return;}
    if(!io39.phase){
        io39.op=s->op;io39.off=__builtin_bswap32(s->offset);
        io39.n=__builtin_bswap32(s->size);io39.i=0;
        io39.deadline=t+freq/2;
        if(io39.op==SEND39||io39.op==RECEIVE39){
            if(!range39(io39.off,io39.n)){finish39(RANGE39);return;}
            io39.phase=1;
        }else{
            if(io39.n!=512||(io39.op!=IDENT39&&io39.op!=SECTOR39)){
                finish39(RANGE39);return;
            }
            if(io39.op==IDENT39)io39.capacity=0;
            else if(!io39.capacity||io39.off>=io39.capacity||io39.off>=0x10000000){
                finish39(io39.capacity?RANGE39:ABSENT39);return;
            }
            io39.phase=2;io39.next=t;
        }
    }
    if(t>=io39.deadline){io39.capacity=0;finish39(TIME39);return;}
    if(io39.phase==1){
        bool write=io39.op==SEND39;
        for(unsigned j=0;j<8 && io39.i<io39.n;j++,io39.i+=2){
            unsigned i=io39.i;
            v=write?((unsigned)s->data[i]<<8)|s->data[i+1]:0;
            if(rp_cycle(&ps,BASE39+io39.off+i,2,write,&v)){finish39(IO39);return;}
            if(!write){s->data[i]=v>>8;s->data[i+1]=v;}
        }
        if(io39.i==io39.n){
            if(write)io39.sends+=io39.n;else io39.reads+=io39.n;
            finish39(OK39);
        }
        return;
    }
    if(t<io39.next)return;
    if(io39.phase!=5){
        if(!byte39(ATA39+28,&v)){finish39(IO39);return;}
        io39.status=v;
        if(!v||v==255||v==0x7f){io39.capacity=0;finish39(ABSENT39);return;}
        if(v&128){io39.next=t+freq/10000;return;}
        if(io39.phase==2){
            if(v&8){finish39(IO39);return;}
            if(!out39(24,io39.op==IDENT39?0xa0:0xe0|(io39.off>>24))){finish39(IO39);return;}
            io39.phase=3;io39.next=t+freq/50000;return;
        }
        if(io39.phase==3){
            if(!(v&64)||(v&0x28)){finish39(ABSENT39);return;}
            unsigned a=io39.off;
            if(io39.op==SECTOR39 && (!out39(8,1)||!out39(12,a&255)||
               !out39(16,(a>>8)&255)||!out39(20,(a>>16)&255))){finish39(IO39);return;}
            if(!out39(28,io39.op==IDENT39?0xec:0x20)){finish39(IO39);return;}
            io39.phase=4;io39.next=t+freq/50000;return;
        }
        if(v&0x21){io39.capacity=0;finish39(IO39);return;}
        if(io39.phase==4){
            if(!(v&8)){io39.next=t+freq/10000;return;}
            io39.phase=5;
        }else{
            if(v&8){finish39(IO39);return;}
            if(io39.op==IDENT39){
                /* Gayle byte lanes. ATA word 49 advertises LBA in bit 9. */
                unsigned caps=leword39(s->data,49);
                if(!(caps&512) && (caps&2)){
                    for(unsigned i=0;i<512;i+=2){
                        uint8_t u=s->data[i];s->data[i]=s->data[i+1];s->data[i+1]=u;
                    }
                    io39.swap=1;
                }else io39.swap=0;
                unsigned fmt=leword39(s->data,106);
                unsigned sectors=leword39(s->data,60)|(leword39(s->data,61)<<16);
                if(!(leword39(s->data,49)&512)||!sectors||sectors>0x10000000||
                   (fmt&0xd000)==0x5000||(leword39(s->data,0)&0x8000)){
                    finish39(UNSUPPORTED39);return;
                }
                io39.capacity=sectors;io39.ids++;
            }else io39.sectors++;
            finish39(OK39);return;
        }
    }
    for(unsigned j=0;j<8;j++){
        if(!rd35(ATA39,&v)){finish39(IO39);return;}
        unsigned i=io39.i,flip=io39.op==SECTOR39?io39.swap:0;
        s->data[i+flip]=v>>8;s->data[i+1-flip]=v;io39.i+=2;
    }
    if(io39.i==512){io39.phase=6;io39.next=t+freq/50000;}
}
void stats39(unsigned *p){
    p[0]=io39.owned;p[1]=io39.prior;p[2]=io39.sends;p[3]=io39.reads;
    p[4]=io39.status;p[5]=io39.irq;p[6]=io39.mask;p[7]=io39.capacity;
    p[8]=io39.ids;p[9]=io39.sectors;p[10]=io39.errors;p[11]=io39.last;
    for(unsigned i=0;i<4;i++)p[12+i]=voices39[i];
}
