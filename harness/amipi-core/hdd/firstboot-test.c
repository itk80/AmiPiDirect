/* SPDX-License-Identifier: MPL-2.0
 * Host/QEMU file backend. Never accept devices or symlinks. */
#define _FILE_OFFSET_BITS 64
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <string.h>
#include <unistd.h>
#include <assert.h>
#include "firstboot.h"
static int fd;
static unsigned cut, writes, split, limit;
static uint64_t media;
static int raw(unsigned lba,unsigned n,uint8_t *p,int wr){
    off_t pos=(off_t)lba*512;
    assert(n && lba+n<=media);
    if(!wr)return pread(fd,p,n*512,pos)==(ssize_t)(n*512);
    assert(lba==0||lba==24||lba==32||lba==40||
           (lba>=FB_BASE && lba+n<=FB_BASE+9)||lba>=limit);
    writes++;
    if(writes==cut){
        unsigned bytes=split==1?n*512:split==2?(lba?197:476):0;
        assert(pwrite(fd,p,bytes,pos)==bytes);
        return 0;
    }
    return pwrite(fd,p,n*512,pos)==(ssize_t)(n*512);
}
int main(int argc,char **argv){
    struct stat s;
    if(argc!=6 || lstat(argv[1],&s) || !S_ISREG(s.st_mode) || s.st_nlink!=1)return 2;
    fd=open(argv[1],O_RDWR|O_NOFOLLOW);
    assert(fd>=0&&!fstat(fd,&s)&&S_ISREG(s.st_mode));
    media=s.st_size/512;
    cut=atoi(argv[2]);split=atoi(argv[3]);limit=FB_BASE+atoi(argv[4]);
    uint8_t m[512];
    assert(raw(0,1,m,0));
    unsigned len=fb_setup(raw,media,m,atoi(argv[5]));
    if(len)assert(direct_mbr(m,media,len));
    printf("%u %u\n",len,writes);
    close(fd);
    return 0;
}
