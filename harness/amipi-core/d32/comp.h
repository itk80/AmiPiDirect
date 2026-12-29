/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
/* Only CPU1 owns the port. Snapshot is consumed synchronously by the D22
 * GPU encoder. A failed operation is reported for the system fallback. */
static inline unsigned comp32(unsigned *args,unsigned off,unsigned val,int wr,
                              unsigned mapped,unsigned (*run)(const unsigned*)){
    if(off==0xa0)return wr?0:0x43353635u;
    if(off==0xd0)return wr?0:0x43353652u;
    if(off<0xa4 || off>0xc4 || (off&3))return 0;
    unsigned k=(off-0xa4)/4;
    if(wr){
        args[k]=val;
        if(k==8)args[k]=mapped==4096?run(args):1;
    }
    return args[k];
}
