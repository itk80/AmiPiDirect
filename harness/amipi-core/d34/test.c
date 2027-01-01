/* SPDX-License-Identifier: MPL-2.0 */
#include <stdio.h>
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include "loader.c"
#include "../../direct-os4/jit/emmc.h"
static unsigned sectors;
static FILE *f;
static int corrupt;
static u8 ram[END34-TEXT34],buf[MAXFILE];
int direct_emmc_read(unsigned a,unsigned n,uint8_t *p){
    assert(n&&n<=8&&in_drive(sectors,a,n));
    if(fseek(f,(262144ull+a)*512,0)||fread(p,512,n,f)!=n)return 0;
    if(corrupt && a==1)p[128]^=1;
    return 1;
}
void loader_log(const char *s,unsigned n){printf("%s %u\n",s,n);}
int main(int argc,char **argv){
    assert(argc==3);
    f=fopen(argv[1],"rb");assert(f);
    u8 mbr[512];assert(fread(mbr,1,512,f)==512);
    sectors=direct_le32(mbr+474);
    assert(!fseek(f,0,SEEK_END) && direct_mbr(mbr,ftell(f)/512,sectors));
    corrupt=1;assert(loader34(sectors,ram,buf)==1);
    corrupt=0;assert(!mount34(&disk,100));
    assert(!elf34(buf,0,0)&&!hunk34(buf,4)&&!relocate(buf,10,1,0));
    int rc=loader34(sectors,ram,buf);if(rc){printf("FAIL %d\n",rc);return rc;}
    u32 n=file34(&disk,"Kickstart/kernel",buf,sizeof buf);
    assert(n==766980);
    buf[n-1]^=1;
    assert(!kernel34(n));
    assert(!elf34(buf,256,1));
    assert(!file34(&disk,"Kickstart/kernel",buf,512));
    assert(!file34(&disk,"Kickstart/../kernel",buf,sizeof buf));
    assert(!file34(&disk,"C:",buf,sizeof buf));
    assert(!file34(&disk,"Kickstart//kernel",buf,sizeof buf));
    assert(!file34(&disk,"Kickstart/not-a-file",buf,sizeof buf));
    FILE *out=fopen(argv[2],"wb");assert(out);
    assert(fwrite(ram,1,0x800000+rd(phys(RW34+0x530+60)),out)==0x800000+rd(phys(RW34+0x530+60)));
    return fclose(out);
}
