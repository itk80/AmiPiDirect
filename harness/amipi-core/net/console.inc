/* SPDX-License-Identifier: MPL-2.0
 * D14.2 standalone DHCP client and read-only UDP 6868 P/L/E console.
 * No disk, command execution or memory access. All offsets are wire order. */
#ifdef D52
#define D14_VERSION "D52"
#elif defined(D15)
#define D14_VERSION "D15"
#elif D14_BUS == 3
#define D14_VERSION "D14.3"
#elif D14_BUS == 4
#define D14_VERSION "D14.4"
#else
#define D14_VERSION "D14.2"
#endif
#ifdef D14_BUS
bool ps_diagnostic(bool,void (*)(const char *));
#endif
#ifdef D16
void pad_poll(uint64_t);
void pad_stats(unsigned *);
#endif
static uint8_t input[1514],output[1514];
static uint32_t ip,xid,offer,server,packets_in,packets_out,requests;
static uint64_t retry,expire;
static unsigned attempts;
static bool virt;
static unsigned u16(const uint8_t *p){return p[0]*256u+p[1];}
static void w16(uint8_t *p,unsigned v){p[0]=v>>8;p[1]=v;}
static void w32(uint8_t *p,unsigned v){w16(p,v>>16);w16(p+2,v);}
static void copy6(uint8_t *p,const uint8_t *q){for(int i=0;i<6;i++)p[i]=q[i];}
static bool same6(const uint8_t *p,const uint8_t *q){
    for(int i=0;i<6;i++)if(p[i]!=q[i])return false;
    return true;
}
static unsigned checksum(const uint8_t *p,unsigned n,unsigned sum){
    for(;n>=2;n-=2,p+=2)sum+=u16(p);
    if(n)sum+=*p<<8;
    while(sum>>16)sum=(sum&65535)+(sum>>16);
    return (~sum)&65535;
}
static unsigned pseudo(const uint8_t *p,unsigned len){
    return u16(p+12)+u16(p+14)+u16(p+16)+u16(p+18)+17+len;
}
#ifdef CM4_RUN
#define PEER CM4_PEER
#include "../c2/io.inc"
#include "../c2/live-net.h"
#if CM4_PEER && defined(RTG_STATS)
#include "../c2/e6.h"
#endif
#endif
#if defined(D19) || defined(CM4_RUN)
#include "../d19/service.inc"
#endif
static void emit(unsigned n){
    if(virt?virt_send(output,n):gem_send(output,n))packets_out++;
}
static void udp(const uint8_t *dst,unsigned addr,unsigned from,unsigned to,unsigned n){
    copy6(output,dst);copy6(output+6,mac);w16(output+12,0x800);
    uint8_t *p=output+14,*u=p+20;
    w16(p,0x4500);w16(p+2,n+28);w32(p+4,0);w32(p+8,0x40110000);
    w32(p+12,ip);w32(p+16,addr);w16(p+10,checksum(p,20,0));
    w16(u,from);w16(u+2,to);w16(u+4,8+n);w16(u+6,0);
    unsigned sum=checksum(u,n+8,pseudo(p,n+8));
    w16(u+6,sum?sum:65535);
    emit(n+42);
}
static void discover(uint64_t now){
    static const uint8_t all[]={255,255,255,255,255,255};
    uint8_t *d=output+42;
    for(int i=0;i<300;i++)d[i]=0;
    w32(d,0x01010600);w32(d+4,xid);d[10]=128;copy6(d+28,mac);
    w32(d+236,0x63825363);
    d[240]=53;d[241]=1;d[242]=offer?3:1;
    unsigned i=243;
    if(offer){
        w16(d+i,0x3204);w32(d+i+2,offer);
        w16(d+i+6,0x3604);w32(d+i+8,server);i+=12;
    }
    d[i]=255;
    udp(all,~0u,68,67,300);
    retry=now+GET(cntfrq_el0)*2;
    attempts++;
}
static char *decimal(char *p,unsigned x){
    if(x>=10)p=decimal(p,x/10);
    *p++='0'+x%10;return p;
}
static void lease(const uint8_t *d,unsigned n,uint64_t now){
    if(n<244 || be(d)!=0x02010600 || be(d+4)!=xid ||
       !same6(d+28,mac) || be(d+236)!=0x63825363)return;
    unsigned id=0,type=0,ttl=0,addr=be(d+16);
    bool end=false;
    for(unsigned i=240;i<n;){
        unsigned tag=d[i++];
        if(!tag)continue;
        if(tag==255){end=true;break;}
        if(i==n)return;
        unsigned len=d[i++];
        if(len>n-i)return;
        if(tag==53 && len==1)type=d[i];
        if(tag==54 && len==4)id=be(d+i);
        if(tag==51 && len==4)ttl=be(d+i);
        i+=len;
    }
    if(!end || !id || !addr || (addr>>24)>=224)return;
    if(type==2 && !offer){
        offer=addr;server=id;attempts=0;discover(now);
    }else if(type==5 && offer==addr && id==server && ttl){
        ip=addr;
#ifdef N3
        expire=now+GET(cntfrq_el0)*(ttl>86400?86400:ttl);
#else
        expire=now+GET(cntfrq_el0)*(ttl>300?300:ttl);
#endif
        char linebuf[24]="IP ",*s=linebuf+3;
        for(int i=24;i>=0;i-=8){s=decimal(s,(ip>>i)&255);*s++=i?'.':0;}
        report(linebuf);report("UDP 6868 OK");
    }
}
static void console_packet(const uint8_t *p,unsigned n,uint64_t now){
    if(n<14 || (p[6]&1))return;
    if(u16(p+12)==0x806 && ip && n>=42 && be(p+14)==0x00010800 &&
       be(p+18)==0x06040001 && be(p+38)==ip && same6(p+6,p+22)){
        copy6(output,p+6);copy6(output+6,mac);w16(output+12,0x806);
        w32(output+14,0x00010800);w32(output+18,0x06040002);
        copy6(output+22,mac);w32(output+28,ip);
        copy6(output+32,p+6);w32(output+38,be(p+28));emit(42);return;
    }
    if(n<43 || u16(p+12)!=0x800)return;
    const uint8_t *h=p+14,*u=h+20,*d=u+8;
    unsigned size=u16(h+2),len=u16(u+4);
    if(h[0]!=0x45 || h[9]!=17 || (u16(h+6)&0xbfff) || size>n-14 ||
       len<9 || size!=len+20 || checksum(h,20,0) ||
       (u16(u+6) && checksum(u,len,pseudo(h,len))))return;
    if(!ip){
        if(u16(u)==67 && u16(u+2)==68)lease(d,len-8,now);
        return;
    }
    if(!same6(p,mac) || be(h+16)!=ip || u16(u+2)!=6868 || !u16(u) ||
       !be(h+12) || h[12]>=224)return;
    uint8_t *r=output+42;
    unsigned count=0;
#ifdef D15
#ifdef D52
#if defined(CM5_BOOT) && defined(CORE_2712)
    /* Fixed read-only HVS6 diagnostics, restricted to the configured peer. */
    if(*d=='h' && len==9 && !virt && started && be(h+12)==PEER){
        volatile unsigned *stats=(void*)0x68201e00ul;
        for(unsigned i=0;i<36;i++)w32(r+3+i*4,stats[16+i]);
        count=144;
    }else if(*d=='H' && len==9 && !virt && started && be(h+12)==PEER){
        volatile unsigned *stats=(void*)0x68201e00ul;
        volatile unsigned *hv=(void*)0x107c580000ul;
        for(unsigned i=0;i<16;i++)w32(r+3+i*4,stats[i]);
        count=64;
        for(unsigned i=0;i<6;i++){
            unsigned ix=(i<3?0x44+32*i:0x118+64*(i-3))/4;
            unsigned st=hv[ix],head=hv[ix+1]&4095;
            w32(r+3+count,st);w32(r+7+count,head);count+=8;
            for(unsigned k=0;k<16;k++,count+=4)
                w32(r+3+count,((st>>13)&3)==2 && head<=4080?hv[4096+head+k]:0);
        }
    }else
#endif
    /* Read-only milestones. Do not touch shared guest memory before launch. */
    if(*d=='T' && len==9 && (virt || be(h+12)==PEER)){
        w32(r+3,boot_ms());
        w32(r+7,(unsigned)virt | ((unsigned)accepting<<1) | ((unsigned)started<<2));
        count=8;
        for(unsigned j=0;j<nstamps;j++,count+=4)w32(r+3+count,stamps[j]);
    }else
#endif
    if(*d=='D' || *d=='B' || *d=='J'){
        if(!virt && be(h+12)!=PEER)return;
        if(!virt && *d=='B'){
            /* AVS_RO TEMP_STATUS conversion from bcm2712_fan.h. */
            unsigned sample=IO(0x107d542200ull);
            int mc=450000-550*(int)(sample&1023);
            temperature=(sample&65536) && mc>0 ? (unsigned)mc:0;
        }
        if(*d=='D'){
            if(!virt)ingest(payload,d,len-8);
            return;
        }
        if(len!=13)return;
        count=*d=='B'?progress_packet(r+3,be(d+1)):serial_packet(r+3,be(d+1));
    }else
#endif
#ifdef D16
#ifdef D19
#ifdef D22
    if(*d=='C' && len==9 && !virt && started && be(h+12)==PEER){
        unsigned n=clocks.samples<120?clocks.samples:120;
        w32(r+3,clocks.samples);
        for(unsigned j=0;j<n;j++)w32(r+7+4*j,clock_at(&clocks,j));
        count=4+4*n;
    }else
    if(*d=='W' && len==9 && !virt && started && be(h+12)==PEER){
        w32(r+3,__builtin_bswap32(__atomic_load_n(&net->wakes,__ATOMIC_ACQUIRE)));
        count=4;
    }else
    if(*d=='Q' && len==9 && !virt && started && be(h+12)==PEER){
        unsigned stats[]={gap_us,rx_peak,tx_peak,rx_overrun,rx_unavailable,tx_busy,net_drop};
        for(unsigned j=0;j<7;j++)w32(r+3+j*4,stats[j]);
        count=28;
    }else
#endif
    if(*d=='N' && len==9 && !virt && started && be(h+12)==PEER){
        w32(r+3,net_out);w32(r+7,net_in);w32(r+11,net_drop);
        w32(r+15,net->enabled);w32(r+19,net->has_ip);count=20;
    }else
#endif
#ifdef D35
#ifdef D38
    if(*d=='V' && len==9 && !virt && started && be(h+12)==PEER){
        extern void stats38(unsigned *);
        unsigned st[14];stats38(st);
        for(unsigned j=0;j<14;j++)w32(r+3+j*4,st[j]);
        count=56;
    }else
#endif
#ifdef D39
#ifdef D40
    if(*d=='Z' && len==9 && !virt && started && be(h+12)==PEER){
        extern void stats40(unsigned *);
#ifdef D41
        enum { n_chip=21 };
#else
        enum { n_chip=13 };
#endif
        unsigned st[n_chip];stats40(st);
        for(unsigned j=0;j<n_chip;j++)w32(r+3+j*4,st[j]);
        count=4*n_chip;
    }else
#endif
    if(*d=='Y' && len==9 && !virt && started && be(h+12)==PEER){
        extern void stats39(unsigned *);
        unsigned st[16];stats39(st);
        for(unsigned j=0;j<16;j++)w32(r+3+j*4,st[j]);
        count=64;
    }else
#endif
    if(*d=='A' && len==9 && !virt && started && be(h+12)==PEER){
        extern void stats35(unsigned *);
        unsigned st[11];stats35(st);
        for(unsigned j=0;j<11;j++)w32(r+3+j*4,st[j]);
        count=44;
    }else
#endif
    if(*d=='I' && len==9 && (virt || be(h+12)==PEER)){
        unsigned stats[6];pad_stats(stats);
        for(unsigned j=0;j<6;j++)w32(r+3+j*4,stats[j]);
        w32(r+27,started?IO(0x68000000)&255:0);
        w32(r+31,started?__builtin_bswap32(IO(0x68201048)):0);
        count=32;
    }else
#endif
#ifdef CM4_RUN
#if CM4_PEER && defined(RTG_STATS)
    if(*d=='X' && len==9 && live4 && be(h+12)==CM4_PEER){
        volatile unsigned *ring=(void *)(uintptr_t)E6_BASE;
        unsigned seq=__builtin_bswap32(__atomic_load_n(ring,__ATOMIC_ACQUIRE));
        w32(r+3,seq);
        w32(r+7,(unsigned)(counter()/(GET(cntfrq_el0)/1000)));
        w32(r+11,q4[0]);
        for(unsigned j=0;j<E6_COUNT;j++)
            w32(r+15+4*j,__builtin_bswap32(ring[1+((seq+j)%E6_COUNT)]));
        count=12+4*E6_COUNT;
    }else
#endif
    if(*d=='O' && len==9 && live4 && be(h+12)==CM4_PEER){
        unsigned stats[]={net_out,net_in,net_drop,net->enabled,net->link,mouse4,pad4.keys,IO(0x68000000)&255};
        for(unsigned j=0;j<8;j++)w32(r+3+j*4,stats[j]);
        count=32;
    }else if(*d=='B' && len==13 && live4){
        w32(r+3,reads4);w32(r+7,worker_ack[0]);
        w32(r+11,__builtin_bswap32(IO(0x68201044)));
        w32(r+15,0);count=16;
    }else if(*d=='J' && len==13 && live4 && be(h+12)==CM4_PEER){
        unsigned pos=be(d+1),end=__builtin_bswap32(IO(0x68210000));
        asm volatile("dmb ish":::"memory");
        if(end>0xfffc || pos>end)return;
        while(pos<end && count<1024)r[3+count++]=*(volatile uint8_t*)(0x68210004ul+pos++);
    }else if(*d=='G' && len==9 && live4 && be(h+12)==CM4_PEER){
        for(unsigned j=0;j<6;j++)w32(r+3+4*j,__builtin_bswap32(IO(0x68232000+4*j)));
        count=24;
    }else if(*d=='K' && len==9 && live4){
        for(unsigned j=0;j<9;j++)w32(r+3+4*j,__builtin_bswap32(q4[4+j]));
        w32(r+39,failed4);w32(r+43,reads4);
        w32(r+47,worker_ack[0]);w32(r+51,__builtin_bswap32(IO(0x68201044)));
        count=52;
    }else
#endif
    if(*d=='P' && len==9){
        static const char pong[]="AmiPi " D14_VERSION;
        for(unsigned i=0;i<sizeof pong;i++)r[3+count++]=pong[i];
    }else if(*d=='L' && len==13){
        unsigned pos=be(d+1);
        if(pos>logged)pos=0;
        w32(r+3,logged);w32(r+7,pos);count=8;
        while(pos<logged && count<512)r[3+count++]=journal[pos++];
    }else if(*d=='E' && len==9){
        w32(r+3,ip);w32(r+7,virt?0:speed);w32(r+11,packets_in);
        w32(r+15,packets_out);w32(r+19,requests);count=20;
    }else return;
    requests++;r[0]=*d;w16(r+1,count);
    udp(p+6,be(h+12),6868,u16(u),3+count);
}
static void serve_net(bool qemu){
    virt=qemu;
    if(virt){
        if(!virt_init()){report("VIRTIO FAIL");return;}
        report("VIRTIO OK");
#ifdef CORE_2711
    }else{
#ifdef CM4_RUN
        if(live4)io4_start();
#endif
#ifdef CM4_RUN
        /* GENET probing can fail while the PHY is settling. Never
         * abandon the SD/USB worker after releasing the PPC core. */
        while(live4 && !genet_init()){
            report("GENET RETRY");
            uint64_t begin=counter();
            while(counter()-begin<GET(cntfrq_el0)){
                service4();io4_poll();
            }
        }
        if(!live4 && !genet_init())
#else
        if(!genet_init())
#endif
        {char msg[]="GENET FAIL 0";msg[11]+=stage;report(msg);return;}
        value("PHY",phy_addr);
        report("GENET OK");
#ifdef CM4_RUN
        if(live4)net_on();
#endif
    }
#else
    }else{
        int rc=rp_attach_hw();
        if(rc){char msg[]="PCIE FAIL 0";msg[10]+=-rc;report(msg);return;}
        report("PCIE RP1 OK");
#ifdef N1
#ifdef CM5_DATA
        if(!pi5b)n1_probe();
#else
        if(!phy_addr)n1_probe();
#endif
#endif
#ifdef D19
        p1_fan(0);
        if(!p1_eth()){
            char msg[]="GEM FAIL 0";msg[9]+=stage;report(msg);
            ps_diagnostic(false,report);
            if(accepting && !remaining)launch();
            return;
        }
#else
        if(!pi5_eth_init()){char msg[]="GEM FAIL 0";msg[9]+=stage;report(msg);return;}
#endif
#ifdef D19
        if(pi5b && !mode)report("GEM NO LINK");
        else
#endif
        report("GEM OK");
    }
#endif
#ifdef D14_BUS
    ps_diagnostic(qemu,report);
#endif
#ifdef D19
    if(!virt && accepting && !remaining){launch();if(started)net_on();}
#endif
    uint64_t hz=GET(cntfrq_el0),start=counter();
    xid=(unsigned)start^be(mac+2);
    for(;;){
#ifdef CM4_RUN
        service4();
#endif
#ifdef CM5_DATA
        if(started)fw_poll();
#endif
        uint64_t now=counter();
        if(!virt){
#ifndef CORE_2711
            if(!pcie2_link_is_up()){
#ifdef N3
                if(started){poll3();continue;}
#endif
                report("PCIE LOST");return;
            }
#endif
            poll_link();
#ifdef CM4_RUN
            if(live4){
                io4_poll();
                net_poll();
                enum net4_action action=net4_step(
                    __atomic_load_n(&net->enabled,__ATOMIC_ACQUIRE), mode!=0, now);
                if(action==NET4_WAIT)continue;
                if(action==NET4_GUEST){
                    unsigned n=gem_receive(input);
                    if(n && !deliver(input,n))console_packet(input,n,now);
                    continue;
                }
            }
#endif
        }
#ifdef D19
        if(started){
#ifdef N3
            poll3();
#endif
#ifdef D22
            net_sample(now);
#endif
            pad_poll(now);sensor_tick(now);net_poll();
            if(__atomic_load_n(&net->enabled,__ATOMIC_ACQUIRE)){
                unsigned n=gem_receive(input);
                if(n && !deliver(input,n))console_packet(input,n,now);
                continue;
            }
        }
#endif
        if(!virt && !mode){
            if(ip || offer){ip=offer=attempts=0;retry=0;xid++;}
            #ifdef D19
            if(started)continue;
#endif
            if(now-start>hz*12){report("LINK FAIL");break;}
            continue;
        }
        start=now;
        if(ip && now>=expire){
#ifdef N3
            if(started){
                ip=offer=attempts=0;retry=0;xid++;
                continue;
            }
#endif
            report("LEASE END");break;
        }
        if(!ip && now>=retry){
            #ifdef D19
            if(started && attempts>=4)attempts=0;
#endif
            if(attempts>=4){report("DHCP FAIL");break;}
            discover(now);
        }
        unsigned n=virt?virt_receive(input):gem_receive(input);
        if(n){packets_in++;console_packet(input,n,now);}
#ifdef D15
#ifdef D19
        if(accepting && !remaining){launch();if(started)net_on();}
#else
        if(accepting && !remaining)launch();
#endif
#if defined(D16) && !defined(D19)
        if(started)pad_poll(now);
#endif
#endif
    }
#ifdef CORE_2711
    if(!virt)genet_stop();
#else
    if(!virt){wr32le(GEM_BASE+NCR,MPE);fence();}
#endif
}
