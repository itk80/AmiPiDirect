/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <string.h>
#include "emmc.h"
#include "clone.h"
#include "n5.h"
static int selected3;
static unsigned bad,seq;
void loader_log(const char *s,unsigned a){(void)s;(void)a;}
static int io3(unsigned op,unsigned a,unsigned n,uint8_t *b){
    if(op==WRITE3){assert(a==START5+4096&&n==1&&seq==0);seq++;return 1;}
    if(op==FLUSH3){assert(!n&&seq==1);seq++;return bad!=4;}
    assert(op==READ3);memset(b,0,n*512);
    if(a==MARK3){
        put3(b,0x41504e33);put3(b+4,bad==1?1:2);put3(b+8,SOURCE5);
        put3(b+12,START5);put3(b+16,LENGTH5);put3(b+508,hash3(2166136261u,b,508));
    }else if(!a){
        b[510]=85;b[511]=170;b[450]=0x76;b[456]=4;b[460]=64;b[461]=1;
        if(bad==2)b[466]=6;
    }else if(a==START5 && bad!=3){
        put3(b,0x5244534b);put3(b+4,16);put3(b+16,512);put3(b+8,0u-0x5244534b-16-512);
    }
    return 1;
}
#define TEST5
#include "system5.inc"
int main(void){
    unsigned info[4];uint8_t b[512];
    for(bad=1;bad<=3;bad++)assert(!direct_emmc_open(info)&&!direct_emmc_write(4096,1,b));
    bad=0;assert(direct_emmc_open(info)==LENGTH5);
    assert(!direct_emmc_read(LENGTH5,1,b)&&direct_emmc_read(LENGTH5-1,1,b));
    assert(!direct_emmc_write(4095,2,b)&&!direct_emmc_write(~0u,1,b));
    assert(!writable5(START5+LENGTH5-1,2)&&!writable5(MARK3,1));
    assert(direct_emmc_write(4096,1,b)&&seq==2);
    seq=0;bad=4;assert(!direct_emmc_write(4096,1,b)&&seq==2);
}
