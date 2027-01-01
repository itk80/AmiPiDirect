/* SPDX-License-Identifier: MPL-2.0 */
#include "service.h"
extern volatile uint8_t wifi_link;
int WiFiPoll(struct SDIO *);
int WiFiStatus(uint8_t *);
int WiFiScanStart(struct SDIO *);
int WiFiRefresh(struct SDIO *);
int WiFiAddress(struct SDIO *,int);
int WiFiLeave(struct SDIO *);
void WiFiForget(void);
int WiFiJoinStart(struct SDIO *,const char *,const char *);
int WiFiSend(struct SDIO *,const uint8_t *,uint32_t);
uint32_t WiFiReceive(uint8_t *);

static void publish(struct RadioService *s,int cable){
    struct RadioBox *b=s->box;
    uint8_t data[WIFI_STATUS_SIZE];
    WiFiStatus(data);
    unsigned flags=WIFI_RADIO | (cable?(WIFI_CABLE|WIFI_ON_CABLE):0)
        | (s->name[0]?WIFI_KNOWN:0) | (s->failed?WIFI_JOIN_FAILED:0);
    data[6]|=flags>>8;
    data[7]|=flags;
    if(__atomic_test_and_set(&b->guard,__ATOMIC_ACQUIRE))return;
    for(unsigned i=0;i<sizeof(data);i++)b->snapshot[i]=data[i];
    __atomic_clear(&b->guard,__ATOMIC_RELEASE);
}
int radio_attach(struct RadioService *s,struct RadioBox *b,struct SDIO *dev){
    if(!s || !b || !dev || radio_caps(b))return 0;
    *s=(struct RadioService){.box=b,.sdio=dev};
    radio_clear(b,sizeof(*b));
    publish(s,0);
    __atomic_store_n(&b->ready,1,__ATOMIC_RELEASE);
    return 1;
}
static void leave(struct RadioService *s){
    if(s->joining || wifi_link)WiFiLeave(s->sdio);
    s->joining=s->via_radio=s->retry_set=s->testing=0;
}
void radio_step(struct RadioService *s,int cable,uint32_t now){
    if(!s || !s->sdio)return;
    struct RadioBox *b=s->box;
    WiFiPoll(s->sdio);
    unsigned cmd=__atomic_load_n(&b->command,__ATOMIC_ACQUIRE);
    if(cmd==RADIO_SCAN)WiFiScanStart(s->sdio);
    if(cmd==RADIO_REFRESH && wifi_link)WiFiRefresh(s->sdio);
    if(cmd==RADIO_LEAVE || cmd==RADIO_JOIN || cmd==RADIO_REMEMBER){
        leave(s);
        WiFiForget();
        radio_clear(s->name,sizeof(s->name));
        radio_clear(s->pass,sizeof(s->pass));
        s->failed=0;
        uint8_t *p=b->request;
        if(cmd!=RADIO_LEAVE && radio_valid(p,sizeof(b->request))){
            for(unsigned i=0;i<p[0];i++)s->name[i]=p[2+i];
            for(unsigned i=0;i<p[1];i++)s->pass[i]=p[34+i];
        }
        radio_clear(p,sizeof(b->request));
    }
    /* A manual test beside a cable uses the radio factory MAC, never
       the guest MAC. REMEMBER defers association until carrier loss. */
    if(s->testing && !cable)leave(s);
    if(cable && !s->testing && (wifi_link || s->joining))leave(s);
    if(cable && s->testing && (wifi_link || (int32_t)(now-s->retry)>=0)){
        s->failed=!wifi_link;
        leave(s); /* WiFiLeave preserves VERIFIED for PiNet */
    }
    int test=cable && cmd==RADIO_JOIN;
    if(s->name[0] && (test || (!cable && !wifi_link &&
        (!s->retry_set || (int32_t)(now-s->retry)>=0)))){
        s->failed=WiFiAddress(s->sdio,test)!=0 ||
            WiFiJoinStart(s->sdio,s->name,s->pass[0]?s->pass:0)!=0;
        s->joining=!s->failed;
        s->testing=test && s->joining;
        s->retry=now+15000;
        s->retry_set=1;
    }
    if(wifi_link)s->joining=0;
    s->via_radio=!cable && !s->testing && wifi_link && s->name[0];
    if(!s->via_radio){
        uint8_t discard[1514];
        for(unsigned i=0;i<64 && WiFiReceive(discard);i++){}
    }
    publish(s,cable);
    if(cmd)__atomic_store_n(&b->command,0,__ATOMIC_RELEASE);
}
int radio_send(struct RadioService *s,const uint8_t *p,unsigned n){
    return s && s->via_radio && p && n>=14 && n<=1514 && WiFiSend(s->sdio,p,n)==0;
}
unsigned radio_receive(struct RadioService *s,uint8_t *p){
    return s && s->via_radio && p?WiFiReceive(p):0;
}
