/* SPDX-License-Identifier: MPL-2.0 */
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char U8;
#define mem_eq(a,b,n) (!memcmp(a,b,n))
#define mem_copy memcpy
extern int sha256_vector(size_t,const unsigned char **,const size_t *,unsigned char *);
static U8 disk[258048*512];
static unsigned writes,cut=~0u;
static int fsector(unsigned l,unsigned n,U8 *p,int wr){
    assert(n&&l<258048&&n<=258048-l);
    if(wr){
        for(unsigned j=0;j<n;j++){
            if(writes++==cut)return 0;
            memcpy(disk+512*(l+j),p+512*j,512);
        }
    }else memcpy(p,disk+512*l,512*n);
    return 1;
}
#include "fat32.h"
static struct bootfs b;
static U8 data[FMAX],old[FMAX],candidate[FMAX];
static void scan(unsigned g){
    memset(&b,0,sizeof b);b.data=data;
    assert(fscan(&b,g));
}
int main(int argc,char **argv){
    assert(argc==4);
    unsigned g=atoi(argv[2]);assert(g==4||g==5);
    FILE *f=fopen(argv[1],"rb");assert(f&&fread(disk,1,sizeof disk,f)==sizeof disk);fclose(f);
    const struct fw_target *t=&fw_targets[g-4];
    f=fopen(argv[3],"rb");assert(f&&fread(candidate,1,FMAX,f)==t->size);fclose(f);
    scan(g);
    unsigned n=fsize32(b.live);
    assert(fget(&b,b.live,old));
    memcpy(data,candidate,t->size);data[0]^=1;assert(!fstage(&b,t)&&!writes);
    data[0]^=1;
    /* Cut at the start, inside the candidate, at FSInfo, between FAT
     * copies and before publishing the trial pair. Verify the normal
     * directory entry and its entire chain from BOTH copies. */
    unsigned blocks=fblocks(t->size)+fblocks(fsize32(b.cfg)),pages=(blocks+127)/128;
    unsigned stops[]={0,blocks/2,blocks-1,blocks,blocks+2,blocks+pages+2,blocks+pages*2+2};
    static U8 meta[4034*512];
    memcpy(meta,disk,sizeof meta);
    for(unsigned i=0;i<sizeof stops/sizeof *stops;i++){
        cut=stops[i];writes=0;
        scan(g);memcpy(data,candidate,t->size);assert(!fstage(&b,t));
        for(unsigned j=0;j<b.pages;j++)assert(!memcmp(disk+512*b.sector[j],b.root+512*j,512)||j==b.pages-1);
        for(unsigned j=0;j<2;j++){
            memcpy(b.fat,disk+512*(32+j*FSZ),sizeof b.fat);
            assert(fget(&b,b.live,data)&&!memcmp(data,old,n));
            assert(fget(&b,b.cfg,data)&&!memcmp(data,b.config,fsize32(b.cfg)));
        }
        memcpy(disk,meta,sizeof meta);
    }
    cut=~0u;scan(g);memcpy(data,candidate,t->size);
    assert(fstage(&b,t));scan(g);assert(ftrial(&b,t));
    assert(fget(&b,b.live,data)&&!memcmp(data,old,n));
    unsigned trial=firstc(b.test)+FBASE;
    disk[512*trial]^=1;assert(!fpromote(&b,t));disk[512*trial]^=1;
    U8 before[16*512];memcpy(before,b.root,sizeof before);
    unsigned count=b.pages,addr[16];memcpy(addr,b.sector,sizeof addr);
    for(unsigned i=0;i<4;i++){
        for(unsigned j=0;j<count;j++)memcpy(disk+512*addr[j],before+j*512,512);
        scan(g);writes=0;cut=i;int ok=fpromote(&b,t);
        scan(g);assert(fget(&b,b.live,data));
        assert((fsize32(b.live)==n&&!memcmp(data,old,n))||
               (fsize32(b.live)==t->size&&!memcmp(data,candidate,t->size)));
        if(ok)assert(b.prev&&fget(&b,b.prev,data)&&!memcmp(data,old,n));
        if(i==3)assert(ok);
    }
    /* A second release keeps the first recovery copy. */
    if(b.empty){
        unsigned prior=firstc(b.prev);
        cut=~0u;memcpy(data,candidate,t->size);
        assert(fstage(&b,t));scan(g);assert(fpromote(&b,t));scan(g);
        assert(b.revisions==2 && firstc(b.prev)!=prior && b.used[prior]);
    }
    puts("PASS staging cuts, corrupt candidate, fallback, promotion cuts and retained backup");
}
