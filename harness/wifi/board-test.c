/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "radio.h"
#include "firmware_container.h"
#include "wifipi.h"
static uintptr_t address[16];
static unsigned value[16],count,now,props;
static unsigned rd(uintptr_t a){
    for(int i=count-1;i>=0;i--)if(address[i]==a)return value[i];
    return 0xffffffff;
}
static void wr(uintptr_t a,unsigned v){
    assert(count<16);
    address[count]=a;value[count++]=v;
}
static unsigned timer(void){return now+=100;}
static int prop(unsigned id,unsigned index,unsigned v,unsigned *out){
    assert(props<4);
    if(props<2)assert(index==1 && id==(props?0x30002:0x38001));
    else assert(id==0x38041 && index==129 && v==props-2);
    *out=props?100000000:1;props++;return 1;
}
static int bad(unsigned a,unsigned b,unsigned c,unsigned *d){return 0;}
static int fail_step,throws,reads_back;
static int scenario(unsigned tag,unsigned id,unsigned val,unsigned *out){
    if(tag==0x30001 || tag==0x30041){
        reads_back++;
        *out=tag==0x30001?1:fail_step==4;
        return throws?0:1;
    }
    props++;
    if(props==fail_step)return throws==2?-1:0;
    *out=tag==0x30002?100000000:1;
    return 1;
}
/* Pi 4B: SET_GPIO_STATE returns global success, status 0, but
 * leaves the response bit clear. Require a separate GET for both edges. */
static unsigned level,wrong_level;
static int pi4_reply(unsigned tag,unsigned id,unsigned val,unsigned *out){
    if(tag==0x30041){
        assert(id==129 && level==reads_back);
        reads_back++;
        *out=level^wrong_level;
        return radio_valid_reply(tag,id,0x80000000,0x80000008,0);
    }
    int ok=prop(tag,id,val,out);
    if(tag!=0x38041)return ok;
    level=val;
    return radio_valid_reply(tag,id,0x80000000,8,0);
}
static void power_test(void){
    struct RadioPlatform p={RPI4B,SOC2711,1,rd,wr,scenario,timer};
    unsigned hz;
    for(fail_step=1;fail_step<=4;fail_step++)for(throws=0;throws<=2;throws++){
        props=count=reads_back=0;
        int ok=radio_prepare(&p,&hz);
        assert(ok==(!throws && fail_step!=2));
        if(!ok)assert(radio_power_error()[7]=='A'+fail_step-1);
        assert(reads_back==(throws!=2 && fail_step!=2));
        if(throws==2)assert(props==fail_step);
    }
    p.property=pi4_reply;
    for(wrong_level=0;wrong_level<=1;wrong_level++){
        props=count=reads_back=0;
        assert(radio_prepare(&p,&hz)==!wrong_level);
        assert(reads_back==2-wrong_level);
    }
    assert(radio_valid_reply(0x38041,129,0x80000000,0x80000004,0));
    assert(!radio_valid_reply(0x38041,129,0x80000000,0x80000008,129));
    assert(!radio_valid_reply(0x30002,1,0x80000000,0x80000008,12));
    puts("PASS E4A-D, readback recovery, explicit rejection and timeout");
}
static void profile(int model,int soc){
    struct RadioPlatform p={model,soc,0,rd,wr,prop,timer};
    unsigned hz=0;
    count=props=0;now=0xfffff000;
    assert(!radio_prepare(&p,&hz) && !count && !props);
    p.wireless=1;
    if(soc==SOC2711){
        assert(radio_controller(&p)==0xfe300000);
        p.property=bad;
        assert(!radio_prepare(&p,&hz) && !count);
        p.property=prop;
        assert(radio_prepare(&p,&hz) && hz==100000000 && props==4 && count==2);
        assert(rd(0xfe2000ec)==0xffff554f);
    }else{
        assert(radio_controller(&p)==0x1001100000ull);
        assert(radio_prepare(&p,&hz) && !props && hz==200000000);
        assert(rd(0x1001100400ull)==0xbfffffff && rd(0x1001100444ull)==0xfffffffe);
        assert(value[count-4]==0xefffffff && value[count-3]==0xffffffff);
        if(soc==SOC2712_C0)assert(rd(0x107d504110ull)==0xffff3434);
        else assert(rd(0x107d50410cull)==0xffff1111);
    }
    assert(now>=165904);
    p.chip=UNKNOWN_SOC;
    assert(!radio_controller(&p));
}
extern int switch_clock_rate(ULONG,ULONG,struct WiFiBase *);
extern void WiFiInject(const uint8_t *,uint32_t);
extern uint32_t WiFiReceive(uint8_t *);
extern int WiFiStatus(uint8_t *);
extern int WiFiPoll(struct SDIO *);
extern int WiFiSend(struct SDIO *,const uint8_t *,uint32_t);
extern volatile uint8_t wifi_link;
static int ok(struct SDIO *s){return 0;}
static unsigned reads;
static void continuous(UBYTE *pkt,ULONG n,struct SDIO *s){
    assert(n==16 && ++reads<=8);
    pkt[0]=16;pkt[2]=239;pkt[3]=255;pkt[5]=2;pkt[7]=12;
}
int main(int argc,char **argv){
    assert(radio_reply(0x38041,0x80000000,0x80000004));
    assert(radio_reply(0x30002,0x80000000,0x80000008));
    assert(!radio_reply(0x30002,0x80000000,0x80000004));
    assert(!radio_reply(0x38041,0x80000001,0x80000008));
    assert(!radio_reply(0x38041,0x80000000,4));
    assert(!strcmp(radio_result(),"WIFI E3 PAYLOAD"));
    power_test();
    profile(RPI4B,SOC2711);profile(CM4,SOC2711);
    profile(RPI5,SOC2712_C0);profile(RPI5,SOC2712_D0);profile(CM5,SOC2712_D0);
    puts("PASS 4B CM4 Pi5 C0/D0 CM5, absent radio, property failure, pin masks, timer wrap");
    static unsigned char blob[1048576] __attribute__((aligned(8)));
    struct WiFiFirmwareFiles files;
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb"); assert(f);
    unsigned n=fread(blob,1,sizeof(blob),f);fclose(f);
    assert(wifiFirmwareParse(blob,n,&files) && files.file[2].size);
    assert(!wifiFirmwareParse(blob,n-1,&files));
    blob[8192]^=1;assert(!wifiFirmwareParse(blob,n,&files));
    blob[8192]^=1;
    puts("PASS standalone AP603WF1, damaged and truncated input rejected");
    unsigned char frame[1514]={0xaa,0x55},other[1514],snap[1208];
    WiFiInject(frame,1514);assert(WiFiReceive(other)==1514 && !memcmp(frame,other,sizeof(frame)));
    assert(!WiFiReceive(other));assert(!WiFiStatus(snap) && snap[3]==1 && !snap[7]);
    puts("PASS injected RX and big-endian status encoder");
    struct SDIO s={.s_RXBuffer=blob,.s_TXBuffer=other,.RecvPKT=continuous,.IsError=ok};
    assert(WiFiPoll(&s)==8 && reads==8);
    wifi_link=1;
    assert(WiFiSend(&s,frame,14)==-1 && reads==8);
    puts("PASS continuous RX bounded, TX without credits yields");
    return 0;
}
