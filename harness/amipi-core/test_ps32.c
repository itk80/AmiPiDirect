/* SPDX-License-Identifier: MPL-2.0 */
#include <stdio.h>
#include <assert.h>
#ifndef DIRECT_W4
#define DIRECT_W4 1
#endif
#include "rp1.c"
static void silent(const char *s){(void)s;}
int main(void){
    assert(play_joy_read(0xc1dff00c,false));
    assert(!play_joy_read(0xc1dff00c,true));
    assert(!play_joy_read(0x01dff00c,false));
    assert(!play_joy_read(0xc1dff00e,false));
    unsigned tests=0;
    for(enum fault f=GOOD;f<=STOP_ERROR;f++){
        if(D14_BUS==3 && f>=NO_GRANT && f<STOP_ERROR)continue;
        claimed=pins=dma=requested=false;
        ps=(struct rp_link){0};
        m=(typeof(m)){.fault=f};
        assert(ps_diagnostic(true,silent)==(f==GOOD));
        assert(!m.invalid && !m.master && !(m.out&32) && !m.enabled);
        assert(ps.unsafe==(f==STOP_ERROR));
        if(f!=STOP_ERROR)assert(!m.chen);
        if(f==NO_CLOCK || f==STRAP || f==MAILBOX || f==BUSY)assert(!m.words);
        if(D14_BUS==3 || (f>=STRAP && f<=TIMEOUT_RX))assert(!m.claims && !m.reads);
        if(f==NO_GRANT || f==RESET_LOW)assert(!m.reads);
        if(f==GOOD){
            assert(m.status==(D14_BUS==3?15:17));
            assert(m.reads==(D14_BUS==3?0:5));
        }
        tests++;
    }
    unsigned forbidden[]={0x00dff180,0x00000fff};
    dma=requested=ps.active=true;
    assert(!send_ps(0,forbidden,2));
    assert(!send_ps(0,forbidden,1));
    forbidden[0]=0x11bfed01; /* CIA ICR would acknowledge pending interrupts. */
    assert(!send_ps(0,forbidden,1));
    puts("PASS isolated PS32 success and fault paths");
    printf("cases=%u stage=%d\n",tests,D14_BUS);
}
