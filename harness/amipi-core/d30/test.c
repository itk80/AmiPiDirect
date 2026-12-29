/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include "audio.h"
int main(void){
    struct Audio30 s={0};unsigned sel=0,last[4]={0};
    observe30(&s,0xdff180,1,2);assert(!s.in);
    for(unsigned i=0;i<=EVENTS;i++)observe30(&s,0xdff0a0,i,4);
    assert(s.drop==1 && s.changes[1].v==1);
    assert(port30(&s,0xe8,PA5_DROP,1,&sel)==1 && port30(&s,0xe8,~0u,1,&sel)==0);
    s.irq[3]++;assert(irqs30(&s,last)==1024 && !irqs30(&s,last));
}
