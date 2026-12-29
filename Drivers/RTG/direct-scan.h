/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
struct DirectStats {
    struct SignalSemaphore lock;
    volatile unsigned calls, timeout, seq, offline, resource, late;
};
static unsigned rtg_ticks(void){
    unsigned t;
    __asm__ volatile("mftb %0":"=r"(t)::"memory");
    return t;
}
/* Each caller needs its own reply port and signal. Sleeping is legal
   here under the same conditions as the card's original WaitTOF. */
static int wait_direct_scan(struct ExecIFace *e,struct DirectStats *stats){
    volatile unsigned *scan=(void*)0xf70160;
    if(scan[0]!=0x52544731u)return 0;
    if(!*(volatile uint32_t*)0xf7011c){stats->offline++;return 0;}
    unsigned seq=scan[1],t=rtg_ticks();
    struct MsgPort *port=e->AllocSysObject(e,ASOT_PORT,0);
    if(!port){stats->resource++;return 0;}
    struct TagItem tags[]={{ASOIOR_Size,sizeof(struct TimeRequest)},
        {ASOIOR_ReplyPort,(ULONG)port},{TAG_END,0}};
    struct TimeRequest *io=e->AllocSysObject(e,ASOT_IOREQUEST,tags);
    int ok=0;
    if(io && !e->OpenDevice(e,"timer.device",UNIT_MICROHZ,&io->Request,0)){
        for(unsigned n=0;;n++){
            /* A preempted task may resume after its deadline. A completed
               scan still satisfies this wait. Only fall back on no progress. */
            unsigned elapsed=rtg_ticks()-t;
            if(scan[1]!=seq){
                if(elapsed>=1620000)stats->late++;
                ok=1;
                break;
            }
            if(n>=64 || elapsed>=1620000){stats->timeout++;break;}
            io->Request.io_Command=TR_ADDREQUEST;
            io->Time.Seconds=0;
            io->Time.Microseconds=500;
            if(e->DoIO(e,&io->Request)){stats->resource++;break;}
        }
        e->CloseDevice(e,&io->Request);
    }else stats->resource++;
    if(io)e->FreeSysObject(e,ASOT_IOREQUEST,io);
    e->FreeSysObject(e,ASOT_PORT,port);
    return ok;
}
