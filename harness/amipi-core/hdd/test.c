/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "gate.h"
#include "extra.h"
static struct dm_work work;
static uint8_t original[4096][512],media[4106][512],sector[512],mbr[512];
static unsigned writes,fail;
static int io(unsigned a,unsigned n,uint8_t *p,int wr){
    assert(n<=8 && a+n<=4096);
    if(wr){writes++;memcpy(original[a],p,n*512);}
    else memcpy(p,original[a],n*512);
    return 1;
}
#define BASE (262144+8388608)
static int raw(unsigned a,unsigned n,uint8_t *p,int wr){
    assert((!a&&n==1)||(a>=BASE&&a-BASE+n<=4106));
    uint8_t *dest=a?media[a-BASE]:mbr;
    if(fail&&a==BASE+16)return 0;
    if(wr)memcpy(dest,p,n*512);else memcpy(p,dest,n*512);
    return 1;
}
static void put(uint8_t *p,unsigned v){
    p[0]=v>>24;p[1]=v>>16;p[2]=v>>8;p[3]=v;
}
static void sum(uint8_t *p){
    put(p+8,0);unsigned n=0;
    for(unsigned i=0;i<128;i++)n-=dm_word(p+4*i);
    put(p+8,n);
}
static struct dm_tail extra;
static unsigned create(int wr){return wr?tail_create(&extra):extra.free;}
static void test_tail(void){
    mbr[510]=85;mbr[511]=170;mbr[450]=12;mbr[455]=8;mbr[459]=0xf0;mbr[460]=3;
    mbr[466]=118;mbr[472]=4;mbr[476]=128;
    tail_init(&extra,BASE+16384,262144,8388608,raw);
    assert(create(0)==16384);mbr[480]=1;assert(!create(1));mbr[480]=0;
    fail=1;assert(!create(1)&&!mbr[482]);fail=0;
    memset(media,88,sizeof media);
    tail_init(&extra,BASE+16384,262144,8388608,raw);
    struct dm g={.work=&work,.extra=create,.io=io};
    assert(dm_port(&g,40,0,0,0)==0x444d0103 && dm_port(&g,41,0,0,0)==16384);
    dm_port(&g,42,0x444d0400,1,1);
    assert(!g.result && !extra.capacity && !create(1));
    for(unsigned i=0;i<4096;i++)assert(!memcmp(media[i],sector,512));
    assert(media[4096][0]==88 && mbr[482]==118);
    tail_init(&extra,BASE+16384,262144,8388608,raw);
    assert(extra.capacity==16384 && !extra.free);
    assert(!tail_io(&extra,4095,2,sector,1));
    assert(!tail_io(&extra,~0u,1,sector,1));
    assert(tail_io(&extra,4096,1,sector,1));
    assert(tail_io(&extra,4096,1,sector,0));
    mbr[498]=238;tail_init(&extra,BASE+16384,262144,8388608,raw);
    assert(!extra.capacity&&!extra.free);
}
int main(int argc,char **argv){
    test_tail();
    uint8_t *r=original[0],*p=original[1];
    if(argc==2){
        FILE *f=fopen(argv[1],"rb");assert(f&&fread(original,1,sizeof original,f)==sizeof original);fclose(f);
    }else{
        put(r,0x5244534b);put(r+4,128);put(r+16,512);put(r+28,1);sum(r);
        put(p,0x50415254);put(p+4,128);put(p+16,~0u);put(p+20,1);put(p+36,0x03444830);
        put(p+128,16);put(p+132,128);put(p+140,16);put(p+144,1);put(p+148,32);
        put(p+164,8);put(p+168,8191);put(p+192,0x444f5307);sum(p);
    }
    struct dm g={.work=&work,.size=8388608,.io=io};
#define COMMAND(op) dm_port(&g,42,0x444d0000|((op)<<8),1,0)
    assert(!dm_stage(&g,0,0,1,r,0));
    for(unsigned i=1;i<=8;i++)assert(dm_port(&g,42,0x444d0100|i,1,0)==2);
    assert(!COMMAND(1));assert(dm_stage(&g,0,1,1,sector,0));
    dm_read(&g,0,1,1,sector,1);assert(!dm_word(sector));
    assert(!COMMAND(3)&&!writes);
    assert(!COMMAND(1));assert(dm_port(&g,43,0,0,60)==2&&!g.active);
    assert(!COMMAND(1));memcpy(sector,p,512);put(sector+20,0);sum(sector);
    assert(dm_stage(&g,0,1,1,sector,0));assert(COMMAND(2)==2&&!writes);
    assert(!COMMAND(1));memcpy(sector,p,512);put(sector+164,9);sum(sector);
    assert(dm_stage(&g,0,1,1,sector,0));assert(COMMAND(2)==2&&!writes);
    assert(!COMMAND(1));assert(dm_stage(&g,0,0,1,r,0));assert(!COMMAND(2)&&writes==1);
    g.io=0;assert(!dm_port(&g,40,0,0,0)&&COMMAND(1)==2);
    puts("PASS RDB gate, timeout, rollback, protected DH0, MBR tail, unit bounds");
}
