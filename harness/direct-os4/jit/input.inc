/* SPDX-License-Identifier: MPL-2.0
 * D10 local QTest mailbox, outside guest RAM. One producer. Byte 0 is
 * published last and cleared when the whole packet has been delivered. */
static void input_tick(uint64_t now)
{
    volatile uint8_t *m=(void *)AT(0x68000000);
    static unsigned pos;
    static uint64_t next;
    unsigned op=m[0];
    if(!op)return;
    asm volatile("dmb ish":::"memory");
    unsigned n=((unsigned)m[1]<<8)|m[2];
#ifdef DIRECT_W4
    if(((op==1 && n && n<=1024) || (op==2 && n==3)) && mget(&MEDIA4->session)){
        static unsigned last_session,ctrl;
        if(last_session!=w4.session){ctrl=0;last_session=w4.session;}
        if(op==1){
            unsigned raw=m[4+pos];
            if((raw&127)==0x63)ctrl=!(raw&128);
            if(ctrl && raw==0x59)user_host_stop(w4.session); /* Ctrl + F10 */
        }
        if(!minput(MEDIA4,op,m+4+pos,n))return;
        if(op==1 && ++pos<n)return;
    }else
#endif
    if(op==1 && n && n<=1024){
        if(now<next || (bus.pending&8) || !(bus.mask&8) || (bus.cia[14]&64))return;
        unsigned raw=m[4+pos++];
        bus.cia[12]=~((raw<<1)|(raw>>7));
        bus.pending|=8;
        bus.intreq|=8;
        next=now+30000000;
        if(pos<n)return;
    }else if(op==2 && n==3){
        bus_mouse(&bus,(int8_t)m[4],(int8_t)m[5],m[6]);
    }else if(op==3 && n && n<=512 && rx.in==rx.out){
        for(unsigned j=0;j<n;j++)queue_op(&rx,true,m[4+j]);
    }else{
        m[3]=1;
    }
    pos=0;
    asm volatile("dmb ish":::"memory");
    m[0]=0;
}
