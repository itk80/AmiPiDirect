/* SPDX-License-Identifier: MPL-2.0
 * Two independent processes on a temporary backing file. No controller emulation. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "persistent.c"
static FILE *disk;
static unsigned size;
void loader_log(const char *msg,unsigned n){printf("%s %u\n",msg,n);}
unsigned loader_open42(unsigned *info){
    info[0]=0x40000;info[1]=size;info[2]=0;
    return size;
}
int __real_direct_emmc_read(unsigned first,unsigned n,uint8_t *p){
    return !fseeko(disk,512ll*(0x40000+first),SEEK_SET) && fread(p,512,n,disk)==n;
}
int __real_direct_emmc_write(unsigned first,unsigned n,uint8_t *p){
    return !fseeko(disk,512ll*(0x40000+first),SEEK_SET) && fwrite(p,512,n,disk)==n &&
        !fflush(disk) && !fsync(fileno(disk));
}
int main(int argc,char **argv){
    assert(argc==3);
    int fresh=!strcmp(argv[1],"write");
    assert(fresh || !strcmp(argv[1],"read"));
    size=!strcmp(argv[2],"4")?0x800000:!strcmp(argv[2],"32")?0x4000000:0x1400000;
    disk=fopen("test.card",fresh?"wb+x":"rb");assert(disk);
    unsigned info[4];
    assert(__wrap_direct_emmc_open(info)==size);
    uint8_t sample[DIRECT_MAX*512],got[sizeof sample];
    for(unsigned i=0;i<sizeof sample;i++)sample[i]=i*23+(i>>9);
    for(unsigned k=0;k<2;k++){
        unsigned a=k?size-DIRECT_MAX:4096;
        sample[0]=k+1;
        if(fresh)assert(__wrap_direct_emmc_write(a,DIRECT_MAX,sample));
        assert(__wrap_direct_emmc_read(a,DIRECT_MAX,got));
        assert(!memcmp(sample,got,sizeof sample));
    }
    assert(!fclose(disk));
    printf("PASS %s %s GiB\n",argv[1],argv[2]);
}
