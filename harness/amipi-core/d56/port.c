/* SPDX-License-Identifier: MPL-2.0
 * Exercise the real APSD dispatcher with page mappings and storage substitutes. */
#include <assert.h>
#include <stdbool.h>
#include <string.h>
#include "../../direct-os4/dma.h"
#define D56
#define D12
#define D17
#define D19
#define D10
static volatile uint8_t cpu[1];
static uint8_t region[4096*17+2],media[65536];
static unsigned hole,commits;
#define AT(pa) (region+((pa)-0x44800000u))
#define put(v) ((void)(v))
#define hex(v) ((void)(v))
#define say(v) ((void)(v))
#define stop() assert(0)
unsigned direct_sr(volatile uint8_t *p,unsigned n){return n;}
static unsigned map(unsigned a,unsigned b,unsigned va,void(*g)(unsigned,uint8_t*)){
    return va==hole?0:va;
}
#define dma_page map
#ifdef D58
static unsigned sent58;
#define SEND58(v) (sent58=(v))
#endif
#ifdef TEST_DM
#include "../hdd/gate.h"
static struct dm_work workspace;
#undef AT
#define AT(pa) ((pa)==0x5b400000u?(uint8_t*)&workspace:region+((pa)-0x44800000u))
#define GET(x) 1u
unsigned dm_capacity(void){return 9000;}
unsigned dm_extra(int create){return 0;}
int dm_store(unsigned a,uint8_t *p){assert(0);return 0;}
int dm_secondary(unsigned a,unsigned n,uint8_t *p,unsigned op){
    if(op){assert(a>=4096);commits++;memcpy(media,p,n*512);}
    else memcpy(p,media,n*512);
    return 1;
}
#endif
#include "../../direct-os4/jit/disk.inc"
unsigned d56_ticks[7];
unsigned direct_emmc_open(unsigned *info){return 0x800000;}
int direct_emmc_write(unsigned a,unsigned n,uint8_t *p){
    commits++; memcpy(media,p,512*n);return 1;
}
int direct_emmc_read(unsigned a,unsigned n,uint8_t *p){
    memcpy(p,media,512*n);return 1;
}
int main(void){
    disk_init();
#ifdef TEST_DM
    assert(!wake58());
    assert(disk(36,0,0)==0x53440113 && disk(76,0,0)==1 && disk(80,0,0)==9000);
    disk(4,0,1);disk(8,1,1);disk(12,0x44800000,1);disk(40,1,1);
    for(unsigned u=0;u<=7;u++){
        disk(0,(u<<16)|2,1);assert(status==2 && !commits);
        disk(0,(u<<16)|0x102,1);assert(status==2 && !commits);
    }
    assert(!dm_access(42,0x444d0102,1));
    region[3]=43;disk(0,0x10102,1);assert(status==8&&!commits);
    disk(60,1,1);
    disk(40,2,1);disk(0,0x10101,1);assert(status==8);
    region[3]=0;disk(0,0x103,1);assert(!status&&region[3]==43);disk(60,2,1);
    assert(!dm_access(42,0x444d0302,1)&&!commits);
    disk(4,4096,1);disk(40,3,1);disk(0,0x10102,1);
    assert(status==8&&commits==1&&media[3]==43);
#elif defined(D58)
    assert(disk(36,0,0)==0x53440103);
    disk(4,4096,1);disk(8,1,1);disk(40,1,1);disk(0,0x101,1);
    assert(status==8 && state58()==DONE58 && q58.local==1);
    disk(60,0x80000001,1);
    assert(!route58(0) && !route58(3) && !route58(256));
    target58=route58(2);q58.worker=1;
    assert(disk(36,0,0)==0x53440103);
    disk(4,4096,1);disk(8,128,1);disk(12,0x44800fff,1);disk(40,1,1);
    memset(region,91,sizeof region);
    hole=0x44810000;
    disk(0,0x102,1);assert(status==4 && !commits && disk(32,0,0)==hole);
    hole=0;disk(0,0x102,1);assert(status==8 && !commits);
    memset(region,11,sizeof region);
    disk(0,2,1);assert(status==9);
    disk(56,1,1);assert(!wake58());
    service58(1);service58(0);assert(commits==1 && q58.remote==1);
    assert(sent58==0x20009);
    assert(wake58() && !wake58() && disk(56,0,0)==3);
    disk(60,2,1);assert(state58()==DONE58);
    disk(60,1,1);assert(!state58());
    disk(40,2,1);disk(0,0x101,1);assert(status==8);
    q58.issued=d56_now()-5401;
    assert(disk(44,0,0)==DONE58 && q58.local==2);
    disk(60,2,1);assert(state58()==DONE58);
    hole=0x44810000;disk(0,0x103,1);assert(status==4 && region[4095]==11);
    hole=0;disk(0,0x103,1);assert(status==0 && state58()==COLLECTED58);
    disk(60,2,1);assert(!state58() && !irq58);
    for(unsigned i=0;i<65536;i++)assert(region[4095+i]==91);
    assert(region[4094]==11 && region[4095+65536]==11);
    disk(0,3,1);assert(status==2);
    disk(0,4,1);assert(status==2);
    disk(40,3,1);disk(4,4095,1);disk(0,0x102,1);assert(status==2 && !state58());
    disk(4,4096,1);disk(8,129,1);disk(0,0x102,1);assert(status==2);
#else
    assert(disk(28,0,0)==64);
    disk(0xc0,0xd5600008,1);assert(disk(28,0,0)==8);
    disk(0xc0,0xd5600080,1);assert(disk(28,0,0)==8);
    disk(0xc0,0xd5600040,1);
    disk(4,4096,1);disk(8,64,1);disk(12,0x44800fff,1);
    memset(region,91,sizeof region);
    hole=0x44808000;
    disk(0,2,1);assert(status==4 && !commits && disk(32,0,0)==hole);
    hole=0;disk(0,2,1);assert(!status && commits==1 && !disk(32,0,0));
    memset(region,11,sizeof region);disk(0,1,1);
    assert(!status && region[4094]==11 && region[4095+32768]==11);
    for(unsigned i=0;i<32768;i++)assert(region[4095+i]==91);
    disk(8,65,1);disk(0,2,1);assert(status==2 && commits==1);
    disk(8,64,1);disk(12,0xffff8001,1);disk(0,2,1);
    assert(status==3 && commits==1);
#endif
}
