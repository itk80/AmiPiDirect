/* SPDX-License-Identifier: MPL-2.0 */
#define N3_CLONE 1
#include "clone.h"
#include <assert.h>
#include <string.h>
static uint8_t media[300][512],mark[512];
static unsigned inject,writes,flushes;
static int source(unsigned a,unsigned n,uint8_t *b){
    assert(n && n<=128 && a+n<=299);
    if(inject==1 && a==128)return 0;
    for(unsigned i=0;i<512*n;i++)b[i]=(a+i/512)*3+i;
    return 1;
}
static int io(unsigned op,unsigned a,unsigned n,uint8_t *b){
    if(op==FLUSH3)return !(++flushes==2 && inject==2);
    assert(n && n<=128 && ((a==MARK3 && n==1) || a+n<=299));
    uint8_t *data=a==MARK3?mark:(uint8_t*)media+a*512;
    if(op==WRITE3){
        writes++;
        if(inject==3 && a==128)return 0;
        memcpy(data,b,n*512);
    }else{
        assert(op==READ3);
        memcpy(b,data,n*512);
        if(inject==4 && a==256)b[n*512-1]^=1;
    }
    return 1;
}
static void note(const char *s,unsigned a){(void)s;(void)a;}
int main(void){
    struct source3 s={299,32,267,source,io,note};
    for(inject=1;inject<=4;inject++){
        memset(media,0,sizeof media);memset(mark,0,sizeof mark);flushes=0;
        assert(!clone3(&s) && !eligible3(&s));
        unsigned saved=writes;
        assert(!clone3(&s)&&writes==saved);
        unsigned backup=inject;inject=0;
        assert(migrate3(&s,1) && eligible3(&s) && !migrate3(&s,1));
        inject=backup;
    }
    inject=0;memset(media,0,sizeof media);memset(mark,0,sizeof mark);
    media[32][0]=42;assert(!clone3(&s));media[32][0]=0;
    s.total=MARK3;assert(!clone3(&s));s.total=299;
    assert(clone3(&s)&&eligible3(&s));
    mark[21]^=1;assert(!eligible3(&s));
}
