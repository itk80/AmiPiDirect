/* SPDX-License-Identifier: MPL-2.0
 * N3 verified clone with the N6 virtual RDB. No raw writes from the guest. */
#pragma once
#include "nv4.h"
#include "../nvme/rdb6.h"
#include "../nvme/clone.h"
static inline int boot4_range(unsigned first,unsigned count){
    return nv4_range(SPAN5,first,count,1) && writable5(START5+first,count) &&
           !(first<8192*512 && first+count>8192*512);
}
static inline int boot4_check(const struct block0 *disk,int (*io)(unsigned,unsigned,unsigned,uint8_t*)){
    const struct source3 src={SOURCE5,START5,LENGTH5,0,io,0};
    uint8_t r[1536],unused[512];
    return nv4_clone(disk) && eligible3(&src) &&
        read0(disk,START5,3,r,sizeof r) && read0(disk,START5+166,1,unused,512) &&
        prepare6(r,unused) && get3(r+512+192)==0x444f5307;
}
static inline int boot4_store(const struct block0 *disk,unsigned a,unsigned n,const uint8_t *src,
        int (*store)(const struct block0*,uint64_t,unsigned,const uint8_t*),int (*flush)(void)){
    static uint8_t verify[4096];
    return boot4_range(a,n) && store(disk,START5+a,n,src) && flush() &&
        read0(disk,START5+a,n,verify,sizeof verify) && same3(src,verify,n*512);
}
