/* SPDX-License-Identifier: MPL-2.0
 * N1, little-endian ARM, polling. Read only unless N2_WRITE. All queue
 * pages and the two-page buffer live in private, noncacheable DMA memory. */
#include "block.h"
struct queue1 {
    volatile uint32_t sq[2][1024],cq[2][1024];
#ifdef N7
    union {volatile uint8_t data[65536];volatile uint64_t words[8192];};
    volatile uint64_t list[512];
#else
    volatile uint8_t data[8192];
#endif
};
static struct queue1 pool1 __attribute__((section(".dma"),aligned(4096)));
static unsigned seq1[2],stride1,ns1,failed1;
static void metric1(const char *label,uint64_t value){
    char msg[40];unsigned n=0;
    while(*label && n<21)msg[n++]=*label++;
    msg[n++]=' ';
    for(int k=value>0xffffffffu?60:28;k>=0;k-=4)
        msg[n++]="0123456789ABCDEF"[(value>>k)&15];
    msg[n]=0;report(msg);
}
static uint64_t dma1(const volatile void *p){return DMA1+(uintptr_t)p;}
static void addr1(unsigned reg,uint64_t addr){
    IO(BAR1+reg)=(uint32_t)addr;IO(BAR1+reg+4)=addr>>32;
}
static int ready1(unsigned want){
    uint64_t t=counter();
    do{
        unsigned s=IO(BAR1+28);
        if(s&2)break;
        if((s&1)==want)return 1;
    }while(counter()-t<bcm2712_cntfrq()*2);
    metric1("N1 CSTS",IO(BAR1+28));return 0;
}
#ifdef N8
/* CPU0 owns both rings. Retain the single DMA buffer until the matched
 * CQ entry is consumed. The admin path still waits during discovery. */
static struct {
    unsigned launching,active,index,op;
    uint64_t start;
} pending8;
static int complete8(void){
    unsigned i=pending8.index,slot=i&7;
    unsigned v=pool1.cq[1][slot*4+3];
    if(((v>>16)&1)==((i>>3)&1)){
        if(counter()-pending8.start<bcm2712_cntfrq())return 0;
    }else{
        fence();
        IO(BAR1+4096+3*stride1)=(slot+1)&7;
        if((v&65535)==((i+1)&65535) && !(v>>17)){
            pending8.active=0;
            return 1;
        }
    }
    failed1=1;pending8.active=0;
    metric1("N8 CMD FAIL",pending8.op);metric1("N8 CQ",v);
    return -1;
}
#endif
/* Admin 01 is Create I/O SQ. I/O SQ defaults to Read only. */
static int command2(unsigned q,unsigned op,unsigned ns,uint64_t prp,unsigned a,unsigned b,unsigned nlb,unsigned bytes){
    if(failed1 || q>1 || bytes>sizeof pool1.data)return 0;
    if(!q && op!=6 && op!=5 && op!=1)return 0;
    if(q && op!=2){
#ifdef N2_WRITE
        if(op!=0 && op!=1)return 0;
#else
        return 0;
#endif
    }
#ifdef N8
    if(pending8.active)return 0;
#endif
    unsigned i=seq1[q]++,slot=i&7,id=(i+1)&65535;
    volatile uint32_t *s=pool1.sq[q]+slot*16,*done=pool1.cq[q]+slot*4+3;
    for(unsigned j=0;j<16;j++)s[j]=0;
    s[0]=(id<<16)|op;s[1]=ns;s[6]=(unsigned)prp;s[7]=prp>>32;
    if(bytes>4096){
        uint64_t next=prp+4096;
#ifdef N7
        if(bytes>8192){
            for(unsigned page=1;page*4096<bytes;page++)pool1.list[page-1]=prp+page*4096;
            next=dma1(pool1.list);
        }
#endif
        s[8]=next;s[9]=next>>32;
    }
    s[10]=a;s[11]=b;s[12]=nlb;
    fence();
    IO(BAR1+4096+2*q*stride1)=(slot+1)&7;
    uint64_t t=counter();
#ifdef N8
    if(q && pending8.launching){
        pending8.index=i;pending8.start=t;pending8.op=op;
        pending8.active=1;
        return 1;
    }
#endif
    unsigned v;
    do{
        v=*done;
        if(((v>>16)&1)!=((i>>3)&1)){
            fence();
            IO(BAR1+4096+(2*q+1)*stride1)=(slot+1)&7;
            if((v&65535)==id && !(v>>17))return 1;
            break;
        }
    }while(counter()-t<bcm2712_cntfrq());
    failed1=1;metric1("N1 CMD FAIL",q<<8|op);metric1("N1 CQ",v);
    return 0;
}
static int issue1(unsigned q,unsigned op,unsigned ns,uint64_t prp,unsigned a,unsigned b){
    return command2(q,op,ns,prp,a,b,0,4096);
}
static uint64_t value1(unsigned offset,unsigned bytes){
    uint64_t v=0;
    while(bytes)v=(v<<8)|pool1.data[offset+--bytes];
    return v;
}
static int read1(void *ctx,uint64_t lba,unsigned count,uint8_t *dst){
    const struct block0 *disk=ctx;
    if(!count || count>sizeof pool1.data/disk->bytes || !command2(1,2,ns1,dma1(pool1.data),lba,lba>>32,count-1,count*disk->bytes))return 0;
#ifdef N8
    if(pending8.active)return 1; /* copy only on completion */
#endif
#ifdef N7
    for(unsigned i=0;i<count*disk->bytes;i+=8){
        uint64_t x=pool1.words[i/8];
        __builtin_memcpy(dst+i,&x,8);
    }
#else
    for(unsigned i=0;i<count*disk->bytes;i++)dst[i]=pool1.data[i];
#endif
    return 1;
}
#ifdef N7
static unsigned max7;
#endif
#if !defined(CM4_NVME) || defined(CM4_NVBOOT)
#include "test2.inc"
#endif
static int probe1(void){
#ifndef CM5_DATA
    static uint8_t buf[4096];
#endif
    uint64_t cap=IO(BAR1);
    cap|=(uint64_t)IO(BAR1+4)<<32;
    metric1("N1 CAP",cap);
    if(cap==UINT64_MAX || (cap&65535)<7 || ((cap>>48)&15) || !(cap&(1ull<<37)))return 0;
    stride1=4u<<((cap>>32)&15);
    if(4096+3*stride1+4>BAR_BYTES1)return 0;
    IO(BAR1+20)=0;
    if(!ready1(0))return 0;
    for(unsigned q=0;q<2;q++)
        for(unsigned i=0;i<1024;i++)pool1.cq[q][i]=0;
    IO(BAR1+12)=~0u;
    IO(BAR1+36)=7|(7<<16);
    addr1(40,dma1(pool1.sq[0]));addr1(48,dma1(pool1.cq[0]));
    fence();
    IO(BAR1+20)=0x460001;
    if(!ready1(1))return 0;
    uint64_t data=dma1(pool1.data);
    if(!issue1(0,6,0,data,1,0))return 0;
#ifdef N7
    unsigned mdts=pool1.data[77];
    max7=(mdts && mdts<4)?(8u<<mdts):128u;
    metric1("N7 MAX",max7);
#endif
    char model[44]="N1 ";
    for(unsigned i=0;i<40;i++){
        unsigned ch=pool1.data[24+i];
        model[3+i]=ch>=32 && ch<127?ch:'?';
    }
    model[43]=0;report(model);
    if(!value1(516,4))return 0;
    if(IO(BAR1+8)>=0x10100){
        if(!issue1(0,6,0,data,2,0))return 0;
        ns1=value1(0,4);
    }else ns1=1;
    metric1("N1 NS",ns1);
    if(!ns1 || ns1==~0u || !issue1(0,6,ns1,data,0,0))return 0;
    unsigned fmt=pool1.data[26]&15,off=128+4*fmt,shift=pool1.data[off+2];
    if(fmt>pool1.data[25] || (pool1.data[26]&0x60) || value1(off,2) ||
       (shift!=9 && shift!=12))return 0;
    struct block0 disk={value1(0,8),1u<<shift,1,&disk,read1};
    disk.max_io=8192/disk.bytes;
    metric1("N1 BLOCKS",disk.blocks);metric1("N1 BYTES",disk.bytes);
    if(disk.blocks<4096 || !issue1(0,5,0,dma1(pool1.cq[1]),7<<16|1,1) ||
       !issue1(0,1,0,dma1(pool1.sq[1]),7<<16|1,1<<16|1))return 0;
#ifndef CM5_DATA
    uint64_t lbas[]={0,1,2048,disk.blocks/2,disk.blocks-1};
    for(unsigned k=0;k<5;k++){
        if(!read0(&disk,lbas[k],1,buf,sizeof buf))return 0;
        unsigned crc=~0u;
        for(unsigned i=0;i<disk.bytes;i++){
            crc^=buf[i];
            for(int j=0;j<8;j++)crc=(crc>>1)^(0xedb88320u&-(crc&1));
        }
        metric1("N1 LBA",lbas[k]);metric1("CRC",~crc);
        /* Second read to a poisoned PRP, compare all bytes. */
        for(unsigned i=0;i<disk.bytes;i++)pool1.data[i]=~buf[i];
        if(!issue1(1,2,ns1,data,lbas[k],lbas[k]>>32))return 0;
        for(unsigned i=0;i<disk.bytes;i++)if(pool1.data[i]!=buf[i])return 0;
    }
    report("N1 READ OK");
#endif
#ifdef CM4_NVME
    nv4_media=disk;nv4_media.context=&nv4_media;
    return 1;
#else
    return test2(&disk,model);
#endif
}
