/* SPDX-License-Identifier: MPL-2.0 */
#include "clock.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    struct ClockLog c={0};
    assert(!target_hz(0) && target_hz(1800000000)==1800000000 && target_hz(2600000000u)==2400000000u);
    for(unsigned i=0;i<241;i++)clock_add(&c,2400000000u,i,51200);
    assert(c.samples==241 && clock_at(&c,0)==((2400u<<16)|(121<<8)|51));
    assert(clock_at(&c,119)==((2400u<<16)|(240<<8)|51));
    puts("PASS CM5 ARM clock cap, unavailable max, sample flags and wrap");
}
