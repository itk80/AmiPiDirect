/* SPDX-License-Identifier: MPL-2.0
 * QEMU only. Read-only MBR slice on the local reference image. */
#include "../../direct-os4/jit/emmc.h"
static unsigned sectors;
static long host(long op,long a,long b,long c){
    long args[]={a,b,c};
    register long x0 asm("x0")=op;
    register long *x1 asm("x1")=args;
    asm volatile("hlt #0xf000":"+r"(x0):"r"(x1):"memory");
    return x0;
}
static long file;
unsigned start2711(void){return 0x40000;}
unsigned card2711(void){
    static const char path[]="/card.img";
    file=host(1,(long)path,1,sizeof(path)-1);
    uint8_t b[512];
    if(file<0 || host(6,file,(long)b,512))return 0;
    sectors=direct_le32(b+474);
    long bytes=host(12,file,0,0);
    return bytes>0 && direct_mbr(b,(uint64_t)bytes/512,sectors)?sectors:0;
}
int direct_emmc_read(unsigned first,unsigned count,uint8_t *dst){
    return count && count<=8 && in_drive(sectors,first,count) &&
      !host(10,file,512L*(0x40000+first),0)&&!host(6,file,(long)dst,512*count);
}
