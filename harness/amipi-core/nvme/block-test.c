/* SPDX-License-Identifier: MPL-2.0 */
#include "block.h"
#include <assert.h>
static unsigned calls;
static int read_test(void *c,uint64_t a,unsigned n,uint8_t *p){
    calls++;return a==*(uint64_t*)c-1 && n==1;
}
int main(void){
    uint8_t b[4096];
    struct block0 d={512ull<<21,512,8,0,read_test};
    d.context=&d.blocks;
    assert(read0(&d,d.blocks-1,1,b,sizeof b));
    assert(!read0(&d,d.blocks,1,b,sizeof b));
    assert(!read0(&d,d.blocks-1,2,b,sizeof b));
    assert(!read0(&d,0,0,b,sizeof b));
    assert(!read0(&d,0,9,b,8192));
    d.blocks=UINT64_MAX;d.bytes=4096;
    assert(!read0(&d,d.blocks-1,2,b,8192));
    assert(!read0(&d,d.blocks-1,1,b,512));
    assert(read0(&d,d.blocks-1,1,b,4096));
    assert(calls==2);
}
