/* SPDX-License-Identifier: MPL-2.0 */
#include <stdio.h>
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "../d14_fdt.h"
#define IO(a) (*(volatile uint32_t*)(uintptr_t)(a))
#define DISPLAY_INFO 0x68201000
static struct {uintptr_t base; unsigned width,height,pitch,bytes;}screen;
extern void report(const char *);
static void w32(uint8_t *p,unsigned v){for(int i=0;i<4;i++)p[i]=v>>(24-8*i);}
#include "load.inc"
int main(void){
    (void)prepare_direct;(void)launch;(void)compatible;uint8_t status[512];
    assert(progress_packet(status,0)==496 && !serial_packet(status,0));
    const uint8_t *a=(void*)"abc";
    size_t n=3;uint8_t hash[32];
    assert(!sha256_vector(1,&a,&n,hash) && be(hash)==0xba7816bf);
    uint8_t packet[CHUNK+5]={0},dst[CHUNK];
    accepting=true;
    ingest(dst,packet,sizeof(packet)-1);
    w32(packet+1,BLOCKS);
    ingest(dst,packet,sizeof(packet));
    assert(remaining==BLOCKS);
    w32(packet+1,0);packet[5]=77;
    ingest(dst,packet,sizeof(packet));packet[5]=0;ingest(dst,packet,sizeof(packet));
    assert(dst[0]==77 && remaining==BLOCKS-1 && received[0]==1);
    puts("PASS SHA + size, bounds, duplicate RAM packets");
}
