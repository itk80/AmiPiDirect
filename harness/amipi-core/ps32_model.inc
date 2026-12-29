/* SPDX-License-Identifier: MPL-2.0
 * RAM-only endpoint for QEMU virt. No RP1 or Amiga devices exist there. */
enum fault { GOOD, STRAP, MAILBOX, BUSY, NO_CLOCK, NO_ROOM, BAD_SIG, TYPE, TAG, TIMEOUT_RX,
             NO_GRANT, FROZEN, WRONG_ID, RESET_LOW, LOST, STOP_ERROR };
static struct {
    enum fault fault;
    unsigned mb[64],event,out,oe,enabled,chen,pos,words,crc,status,reads,beam,claims;
    unsigned ch[12],mux[28],pulses;
    bool master,invalid,spi_loaded,spi_config,rx_push;
} m;
static unsigned model_read(unsigned a){
    if(a>=0x40ff00 && a<0x410000)return m.mb[(a-0x40ff00)/4];
    if(a==0x800c)return m.event;
    if(a==EN)return m.fault==BUSY?2:m.chen;
    if(a==RIO)return 0x20010|(m.fault==NO_CLOCK?0:1<<22)|(m.fault==NO_ROOM?0:1<<27)|(m.fault==STRAP?1<<24:0)|(m.fault==RESET_LOW?0:1<<26);
    return 0;
}
static void model_tx(unsigned w){
    if(m.enabled==1){
        if(!m.words){
            m.crc=~0u;
            if(!m.spi_loaded || !m.spi_config || m.mux[10]!=7 || m.mux[22]!=7 ||
               m.pulses!=2 || (m.out&32) || !(m.oe&32))m.invalid=true;
        }
        for(int i=24;i>=0;i-=8)m.crc=crc_byte(m.crc,w>>i);
        m.words++;
        return;
    }
    if(m.enabled!=3 || !(m.chen&2) || !(m.out&m.oe&32) ||
       m.words!=164173 || ~m.crc!=0x4e008553 || m.pos>RP_WORDS-2){m.invalid=true;return;}
    if(w==0x30008021){m.claims++;m.master=m.fault!=NO_GRANT;return;}
    if(w==0x30000021){m.master=false;return;}
    if(m.fault==TIMEOUT_RX)return;
    if((w>>16)==0x3001){
        unsigned tag=(w&15)<<17;
        m.status++;
        if(m.fault==LOST && m.reads)m.master=false;
        rxring[m.pos++]=tag|(m.fault==TYPE?0x4000:0x2000)|m.master;
        rxring[m.pos++]=(0x80010000|tag|(m.fault==BAD_SIG?0x5053:0x5032))^(m.fault==TAG?0x20000:0);
        return;
    }
    if(!m.master){m.invalid=true;return;}
    unsigned v;
    switch(w&0xf0ffffff){
    case 0xc0dff004:v=0xa300;break;
    case 0xc0dff006:v=0x2030+(m.fault==FROZEN?0:m.beam++*0x1000);break;
    case 0xc0dff07c:v=m.fault==WRONG_ID?0xfc:0xf8;break;
    case 0x10bfe001:v=255;break;
    default:m.invalid=true;return;
    }
    m.reads++;
    rxring[m.pos++]=(((w>>24)&15)<<17)|v;
}
static void model_write(unsigned a,unsigned v){
    if(a>=0x40ff00 && a<0x410000){m.mb[(a-0x40ff00)/4]=v;return;}
    if(a>=0x188200 && a<0x188230){m.ch[(a-0x188200)/4]=v;return;}
    if(a>=GPIO && a<GPIO+28*8){m.mux[(a-GPIO)/8]=v;return;}
    switch(a){
    case 0xb00c:m.event=0;break;
    case 0xa008:{
        unsigned op=m.mb[0]>>16,arg=m.mb[1];
        if(m.fault==MAILBOX)break;
        m.event=1;
        m.mb[0]=op==1?20:op==2?8:4;
        m.mb[1]=0;
        if(op==2){m.mb[1]=3;m.mb[2]=38;}
        if(op==4){
            m.mb[1]=arg>>16;
            if(arg==3 && m.mb[2]==0x630180a0 && m.mb[3]==0x13e1)m.spi_loaded=true;
        }
        if(op==10 && !arg && m.mb[2]==65536 && m.mb[3]==8192 &&
           m.mb[4]==0x40000000 && m.mb[5]==0x2010580a)m.spi_config=true;
        if(op==25 && (arg&65535)<28)m.mux[arg&65535]=arg>>16;
        if(op==23 && arg==1)m.rx_push=m.mb[2]==0x80000001;
        if(op==17)m.enabled=arg>>16?arg&15:0;
        break;
    }
    case SET:
        if(v==192 && (m.oe&192)==192 && !(m.out&192))m.pulses++;
        if(v==32 && (m.mux[3]!=7 || m.mux[6]!=7 || !m.rx_push ||
                     m.ch[0]!=0x40178014 || m.ch[1]!=0xc0 ||
                     m.ch[2]!=(unsigned)(uintptr_t)rxring || m.ch[3]!=16 ||
                     m.ch[4]!=4095 || m.ch[8]!=0x3b5 || m.ch[9]!=0x700012))m.invalid=true;
        m.out|=v;break;
    case CLR:m.out&=~v;break;
    case SET+4:m.oe|=v;break;
    case CLR+4:m.oe&=~v;break;
    case EN:if((v&512) && ((v&2)||m.fault!=STOP_ERROR))m.chen=v&2;break;
    case TX:model_tx(v);break;
    }
}
