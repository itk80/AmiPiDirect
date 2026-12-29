/* SPDX-License-Identifier: MPL-2.0 */
#include "classic_bus.h"
#define CHECK(c) do { if (!(c)) return __LINE__; } while (0)
#define WR(a,n,d) do { v=(d); CHECK(bus_cycle(&s,t,a,n,true,&v)); } while (0)
#define RD(a,n,d) CHECK(bus_cycle(&s,t,a,n,false,&v) && v==(d))
int bus_test(void)
{
    struct ClassicBus s;
    struct BusGate gate={.mask=0x40};
    CHECK(!gate_line(&gate,3));
    gate_write(&gate,6,0x40);
    CHECK(!gate_line(&gate,3));
    gate_write(&gate,6,0x85);
    CHECK(!gate_line(&gate,2) && gate_line(&gate,3));
    CHECK(gate_read(&gate,6,3)==0x25);
    gate_write(&gate,6,0xbf);
    CHECK(gate_read(&gate,6,2)==0x2f && gate_line(&gate,2));
    gate_write(&gate,5,0x81);
    CHECK(!gate_line(&gate,3) && gate_read(&gate,6,3)==0x3f);
    gate_write(&gate,5,1);
    gate_write(&gate,6,0xc0);
    CHECK(!gate_line(&gate,3));
    gate_write(&gate,6,0x40);
    CHECK(!gate_line(&gate,0) && gate_line(&gate,2));
    uint64_t t=0;
    uint32_t v;
    bus_reset(&s,t);
    RD(0xbfe001,1,255);
    WR(0xbfe201,1,3);
    WR(0xbfe001,1,0);
    RD(0xbfe001,1,252);
    RD(0xdff016,2,0x5500);
    bus_mouse(&s,-2,3,7);
    RD(0xdff00a,2,0x03fe);
    RD(0xbfe001,1,188);
    RD(0xdff016,2,0x5000);
    bus_mouse(&s,2,-3,0);
    RD(0xdff00a,2,0);
    RD(0xbfe001,1,252);
    RD(0xdff016,2,0x5500);
    RD(0xdff004,4,0xa0000000);
    WR(0xdff180,4,0x12345678);
    RD(0xdff182,2,0x5678);
    CHECK(!bus_cycle(&s,t,0xdff001,2,false,&v));
    CHECK(!bus_cycle(&s,t,0xbfe401,2,false,&v));
    WR(0xbfe401,1,9);
    WR(0xbfe501,1,0);
    WR(0xbfed01,1,0x81);
    WR(0xbfee01,1,0x19);
    t=14000;
    RD(0xbfe401,1,0);
    CHECK(!bus_ipl(&s));
    t=15000;
    RD(0xbfee01,1,8);
    RD(0xdff01e,2,8);
    CHECK(!bus_ipl(&s));
    WR(0xdff09a,2,0xc028);
    CHECK(bus_ipl(&s)==2);
    t=20000000;
    RD(0xdff01e,2,40);
    CHECK(bus_ipl(&s)==3);
    WR(0xdff09c,2,32);
    CHECK(bus_ipl(&s)==2);
    CHECK(bus_reply(&s,t,t-1,0xbfed01,1,false,&v)==BUS_TIMEOUT);
    RD(0xbfed01,1,129);
    RD(0xbfed01,1,0);
    WR(0xdff09c,2,8);
    CHECK(!bus_ipl(&s));
    WR(0xbfee01,1,17);
    t+=1000000;
    RD(0xbfe401,1,0);
    CHECK(bus_ipl(&s)==2);
    bus_reset(&s,t);
    RD(0xdff01e,2,0);
    RD(0xbfe501,1,255);
    CHECK(!bus_ipl(&s));
    return 0;
}
