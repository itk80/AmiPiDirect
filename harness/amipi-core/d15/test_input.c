/* SPDX-License-Identifier: MPL-2.0 */
#include <stdint.h>
#include <assert.h>
#include "input.h"
#include "timebase.h"
int main(void){
    uint64_t limit=UINT64_MAX/1000000000;
    assert(elapsed_ns(limit+1,54000000)>elapsed_ns(limit,54000000));
    assert(elapsed_ns(54000000ull*86400,54000000)==86400000000000ull);
    struct Pad p={0};
    uint8_t b[8]={0};
    publish(&p,b,0xff01,0);assert(!b[0]);
    publish(&p,b,0x01fe,3);
    assert(b[0]==2 && b[4]==253 && b[5]==2 && b[6]==3);
    capture(&p,~0x40u);capture(&p,~0x41u);capture(&p,0);
    publish(&p,b,0,0);assert(b[0]==2);
    b[0]=0;publish(&p,b,0,0);assert(b[0]==1 && b[4]==32);
    b[0]=0;publish(&p,b,0,0);assert(b[4]==160 && p.keys==2);
    for(int i=0;i<64;i++)capture(&p,~2u);
    assert(p.dropped==1);
}
