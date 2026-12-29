/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include "comp.h"
static unsigned hits;
static unsigned run(const unsigned *a){assert(a[8]==3 && a[0]==42);hits++;return 7;}
int main(void){
    unsigned a[9]={0};
    assert(comp32(a,0xa0,0,0,0,run)==0x43353635u);
    comp32(a,0xa4,42,1,4096,run);
    assert(comp32(a,0xc4,3,1,4095,run)==1 && !hits);
    assert(comp32(a,0xc4,3,1,4096,run)==7 && hits==1);
    assert(comp32(a,0xc4,0,0,4096,run)==7 && hits==1);
    assert(!comp32(a,0xc5,0,1,4096,run));
}
