/* SPDX-License-Identifier: MPL-2.0 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdbool.h>
#include <assert.h>
#include <string.h>
#define MIN(a,b) ((a)<(b)?(a):(b))
enum { SPR_SDR1 };
typedef struct { struct { uint32_t spr[1],sr[16]; } env; } PowerPCCPU;
static uint8_t block[4096];
static uint32_t location=0x44000000, tag=0x80000000, pte=0x45300002;
static void store(uint8_t *p,uint32_t v)
{
    for (unsigned i=0;i<4;i++) p[i]=v>>(24-8*i);
}
static void cpu_physical_memory_read(uint32_t pa,uint8_t *b,unsigned n)
{
    if (pa>=0x45300000 && pa<=0x45301000-n) {
        memcpy(b,block+(pa-0x45300000),n);
        return;
    }
    assert(n==64);
    memset(b,0,n);
    if (pa==location) {
        store(b+56,tag);
        store(b+60,pte);
    }
}
static void cpu_physical_memory_write(uint32_t pa,uint8_t *b,unsigned n)
{
    assert(pa>=0x45300000 && pa<=0x45301000-n);
    memcpy(block+(pa-0x45300000),b,n);
}
#include "sd.inc"
int main(void)
{
    PowerPCCPU cpu={.env.spr={0x4400007f}};
    sd_start(&cpu);
    assert(sd_access(20,4,false,0)==0x41505344);
    sd_access(8,4,true,1);
    sd_access(12,4,true,0x40000000);
    sd_access(0,4,true,1);
    assert(!sd_status && !memcmp(block,"RDSK",4));
    assert(sd_submit(2)==7 && sd_writes==1);
    sd_lba=8388608;
    assert(sd_submit(1)==2);
    sd_lba=0;
    sd_count=9;
    assert(sd_submit(1)==2);
    sd_count=1;
    sd_buffer=0x40001000;
    assert(sd_submit(1)==4 && sd_fault==sd_buffer);
    sd_buffer=0x40000f00;
    memset(block,0xaa,sizeof block);
    assert(sd_submit(1)==4 && sd_fault==0x40001000 && block[0xf00]==0xaa);
    cow_start();
    sd_buffer=0x40000000;
    memset(block,0xa5,512);
    assert(sd_submit(2)==0);
    memset(block,0,512);
    assert(sd_submit(1)==0 && block[0]==0xa5 && block[511]==0xa5 && cow_hits==1);
    memset(block,0x5a,512);
    assert(sd_submit(2)==0 && cow_used==1);
    assert(sd_submit(1)==0 && block[511]==0x5a);
    assert(fseeko(sd_image,262144LL*512,SEEK_SET)==0);
    assert(fread(block,1,4,sd_image)==4 && !memcmp(block,"RDSK",4));
    assert(cow_put(8388608,1,block)==7);
    assert(sd_access(0xe0,4,false,0)==0xffffffff);
    sd_access(0xe0,4,true,65);
    assert(sd_access(0xe0,4,false,0)==65);
    location=0x447fffc0;
    tag|=64;
    assert(dma_page(0x4400007f,0,0x40000034,sd_group)==0x45300034);
    pte=0x45300003;
    assert(!dma_page(0x4400007f,0,0x40000034,sd_group));
    pte=0x44000002;
    assert(!dma_page(0x4400007f,0,0x40000034,sd_group));
    assert(!dma_page(0,0,0x40000034,sd_group));
    return 0;
}
