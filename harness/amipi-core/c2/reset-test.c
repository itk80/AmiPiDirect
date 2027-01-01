/* SPDX-License-Identifier: MPL-2.0 */
#include "reset4.h"
#define EXPECT(t,l,b,result) if(reset4_step(&s,t,1000,l,b)!=result)return __LINE__
int main(void){
    struct reset4_state s={0};
    EXPECT(0,true,false,RUN4);
    EXPECT(2000,true,false,RUN4);
    EXPECT(2100,false,false,RUN4);
    EXPECT(2350,false,false,RUN4);
    EXPECT(2400,true,false,HOLD4);
    EXPECT(2401,false,false,RUN4);
    EXPECT(3200,false,false,RUN4);
    EXPECT(3300,true,false,HOLD4);
    EXPECT(3305,true,false,HOLD4);
    EXPECT(6000,true,false,HOLD4);
    EXPECT(6010,false,false,HOLD4);
    EXPECT(6450,false,true,HOLD4);
    EXPECT(6949,false,false,HOLD4);
    EXPECT(6950,false,false,REBOOT4);
    EXPECT(7500,false,false,HOLD4);
    return 0;
}
