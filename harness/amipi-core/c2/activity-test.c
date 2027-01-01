/* SPDX-License-Identifier: MPL-2.0 */
#include "activity.h"
#include <stdio.h>
int main(void){
    struct Activity4 a[4]={0};
    uint64_t now=0x100000020ull;
    if(status4(a,now,100)!=0x8000000fu)return 1;
    for(unsigned i=0;i<4;i++)a[i].stamp=now;
    for(unsigned i=0;i<4;i++){
        a[i].stamp=now-201;
        if(status4(a,now,100)!=(0x80000000u|(1u<<i)))return 2;
        a[i].stamp=now+1;
    }
    if(status4(a,now,100)!=0x80000000u)return 3;
    a[0].stamp=a[2].stamp=now-200;
    if(status4(a,now,100)!=0x80000000u || status4(a,now+1,100)!=0x80000005u)return 4;
    puts("CM4 missing, stale, concurrent and recovered core pulses OK");
    return 0;
}
