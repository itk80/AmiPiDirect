/* SPDX-License-Identifier: MPL-2.0 */
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include "service.h"
volatile uint8_t wifi_link;
static int joins,leaves,scans,rx,factory;
int WiFiAddress(struct SDIO *s,int own){factory=own;return 0;}
int WiFiPoll(struct SDIO *s){return 0;}
int WiFiStatus(uint8_t *p){memset(p,0,WIFI_STATUS_SIZE);p[3]=1;p[7]=wifi_link;return 0;}
int WiFiScanStart(struct SDIO *s){scans++;return 0;}
int WiFiRefresh(struct SDIO *s){return 0;}
int WiFiLeave(struct SDIO *s){wifi_link=0;leaves++;return 0;}
void WiFiForget(void){}
int WiFiJoinStart(struct SDIO *s,const char *name,const char *pass){
    assert(!strcmp(name,"lab") && !pass);joins++;return 0;
}
int WiFiSend(struct SDIO *s,const uint8_t *p,uint32_t n){return 0;}
uint32_t WiFiReceive(uint8_t *p){if(!rx)return 0;rx=0;return 14;}
int main(void){
    struct RadioBox b={0};struct RadioService s;
    uint8_t data[1514]={3,0,'l','a','b'};
    assert(!radio_caps(&b) && radio_request(&b,5,0,0));
    assert(!radio_attach(&s,&b,NULL));
    assert(radio_attach(&s,&b,(struct SDIO *)&s) && radio_caps(&b)==10);
    assert(radio_request(&b,7,data,97));
    data[1]=7;assert(radio_request(&b,7,data,98));data[1]=0;
    assert(!radio_request(&b,9,data,98) && radio_request(&b,5,0,0));
    radio_step(&s,1,0);assert(!joins && !s.via_radio);
    for(unsigned i=0;i<98;i++)assert(!b.request[i]);
    assert(!radio_request(&b,4,data,WIFI_STATUS_SIZE) && data[6]==14 && data[7]==16);
    radio_step(&s,0,0xfffffff0);radio_step(&s,0,1);assert(joins==1);
    wifi_link=1;radio_step(&s,0,2);rx=1;
    assert(s.via_radio && radio_send(&s,data,14) && radio_receive(&s,data)==14);
    assert(!radio_send(&s,data,1515));
    assert(!radio_request(&b,5,0,0));radio_step(&s,0,3);assert(scans==1);
    rx=1;radio_step(&s,1,4);assert(!rx && !s.via_radio && leaves==1 && !radio_send(&s,data,14));
    radio_step(&s,0,5);assert(joins==2);
    assert(!radio_request(&b,8,0,0));radio_step(&s,0,6);
    assert(!s.name[0] && !s.pass[0] && !b.command);
    uint8_t test[98]={3,0,'l','a','b'};
    assert(!radio_request(&b,7,test,98));radio_step(&s,1,7);
    assert(factory && s.testing && !s.via_radio);
    wifi_link=1;radio_step(&s,1,8);
    assert(!s.testing && !wifi_link && !s.via_radio && !s.failed);
    radio_step(&s,0,9);assert(!factory && s.joining);
    assert(!radio_request(&b,7,test,98));radio_step(&s,1,10);
    radio_step(&s,1,15010);assert(!s.testing && s.failed && !wifi_link);
    puts("PASS manual cable-side validation, timeout, station MAC restore");
    puts("PASS APWF status, scan, bounds, busy, cable priority, retry, TX/RX and leave");
    return 0;
}
