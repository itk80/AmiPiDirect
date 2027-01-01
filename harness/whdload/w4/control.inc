/* SPDX-License-Identifier: MPL-2.0
 * Single monitor producer (CPU1). Only CPU3 runs the host. Protocol for
 * trusted local programs, not a way to receive executables from the LAN.
 */
#include "abi.h"
#include "play.inc"
#include "user_host.h"
#include "user_saves.h"
_Static_assert(USER_NO_MEMORY==W4_OOM,"PPC status ABI");
static struct {
    unsigned phase, session, len, pos, result, crc, ack, prior_size, prior_crc;
    struct user_saves saves;
} w4;
static int w4_busy(void){return w4.phase!=W4_FREE;}
static int w4_idle(unsigned status){
    return (status&255)==USER_IDLE || (status&255)==USER_ERROR;
}
extern volatile int user_gpu_taken,user_gpu_other,user_gpu_lost;
static void w4_release(void){
    asm volatile("dsb sy":::"memory");
    __atomic_store_n(&user_gpu_taken,0,__ATOMIC_SEQ_CST);
}
static int w4_claim(void){
    int expected=0;
    if(!STATE22(0x68) || !__atomic_compare_exchange_n(&user_gpu_taken,&expected,1,0,
       __ATOMIC_SEQ_CST,__ATOMIC_SEQ_CST))return 0;
    if(__atomic_load_n(&user_gpu_other,__ATOMIC_SEQ_CST))goto refuse;
    __atomic_store_n(&user_gpu_lost,1,__ATOMIC_SEQ_CST);
#ifdef CM4_MESA
    extern int raspi_v3d_reset(void);
    if(raspi_v3d_reset())goto refuse;
#else
    /* Stop AXI and keep it stopped until the next GPU owner resets V3D. */
#ifdef W4_MODEL
    volatile uint32_t *hub=(void*)AT(0x58a00000);
#else
    volatile uint32_t *hub=(void*)0xffffffb000000000ull;
#endif
    uint64_t deadline=GET(cntpct_el0)+GET(cntfrq_el0)/10;
    if(!STATE22(0x64) || !STATE22(0x6c))goto refuse;
    hub[0x604/4]=__builtin_bswap32(2);
    asm volatile("dsb sy":::"memory");
    while(__builtin_bswap32(hub[0x600/4])&0x7f7f0038)
        if(GET(cntpct_el0)>=deadline)goto refuse;
#endif
    asm volatile("dsb sy":::"memory");
    return 1;
refuse:
    w4_release();
    return 0;
}
static void w4_drop(void){
    user_host_saves=NULL;
    user_host_keep_as(USER_EMULATOR,NULL,0,0,0);
    w4_release();
    w4.phase=W4_FREE;
}
static unsigned w4_control(unsigned cmd){
    switch(cmd){
    case W4_BEGIN:
        if(mget(&MEDIA4->magic)!=PLAY_READY || w4_busy() || !w4_idle(user_host_status()) || !w4_claim())return USER_BUSY;
        w4.phase=W4_LOAD;
        w4.prior_size=w4.prior_crc=w4.session=w4.len=w4.pos=w4.ack=w4.crc=0;
        w4.saves=(struct user_saves){.buffer=(void*)AT(W4_SAVES),.capacity=USER_SAVES_MB<<20};
        return USER_OK;
    case W4_CANCEL:
        if(w4.phase!=W4_LOAD)return USER_BUSY;
        w4_drop();
        return USER_OK;
    case W4_IMPORT:
        if(w4.phase!=W4_LOAD || !w4.len || w4.len>w4.saves.capacity || (w4.len&511) ||
           w4.len!=w4.pos || w4.crc!=user_saves_crc(AT(W4_ARCHIVE),w4.len))return USER_NO_PROGRAM;
        for(unsigned k=0;k<w4.len;k++)
            ((uint8_t*)w4.saves.buffer)[k]=((uint8_t*)AT(W4_ARCHIVE))[k];
        w4.prior_size=w4.saves.size=w4.len;w4.prior_crc=w4.saves.crc=w4.crc;
        w4.pos=w4.len=0;
        return USER_OK;
    case W4_START:{
        if(w4.phase!=W4_LOAD)return USER_BUSY;
        if(!w4.len || w4.pos!=w4.len || w4.crc!=user_saves_crc(AT(W4_ARCHIVE),w4.len))
            return USER_NO_PROGRAM;
        user_host_keep_on_demand(USER_EMULATOR,AT(W4_ARCHIVE),w4.len,W4_POOL,W4_MB,128);
        user_host_saves=&w4.saves;
        play4(1);
        unsigned r=user_host_start(USER_EMULATOR,&w4.session);
        if(!r)w4.phase=W4_ACTIVE;else play4(0);
        return r;
    }
    case W4_CHECKPOINT:
        if(w4.phase!=W4_ACTIVE)return USER_BUSY;
        user_host_saves_checkpoint();
        return USER_OK;
    case W4_REWIND:
        if(w4.phase!=W4_DRAIN)return USER_BUSY;
        w4.pos=0;
        return USER_OK;
    case W4_RELEASE:
        if(w4.phase!=W4_DRAIN || w4.ack!=w4.saves.generation ||
           (w4.saves.generation && w4.pos!=w4.saves.size))return USER_BUSY;
        w4_drop();
        return USER_OK;
    default:return USER_NO_PROGRAM;
    }
}
static unsigned w4_port(unsigned i,unsigned v,int wr){
    /* Read-only telemetry must never advance the W4_DATA save cursor. */
    if(i==W4_PINS || i==W4_VIDEO){
        if(wr || (w4.phase!=W4_ACTIVE && w4.phase!=W4_DRAIN))return 0;
        unsigned pins=mget(&MEDIA4->stick);
        if(i==W4_VIDEO)return (mget(&MEDIA4->shown)<<8)|(pins&63);
        return 0x57000000u|((mget(&MEDIA4->sampled)&63)<<16)|(pins&0x3f3f);
    }
    unsigned status=user_host_status();
    if(w4.phase==W4_ACTIVE && w4_idle(status)){
        play4(0);
        if(__atomic_load_n(&MEDIA4->reading,__ATOMIC_SEQ_CST)){
            /* A scanout may hold the last frame through vblank. The UI
             * samples phase and identity separately; zero detaches it. */
            if(!wr && i==W4_SESSION)return w4.session;
            if(!wr && i==W4_CMD)return W4_ID;
            if(!wr && i==W4_STATUS)return status;
            return i==W4_PHASE?W4_ACTIVE:0;
        }
        mput(&MEDIA4->shown,mget(&MEDIA4->posted));
        w4.phase=W4_DRAIN;
        w4.pos=0;
    }
    switch(i){
    case W4_PRIOR_SIZE:
        /* Writes set the local Unix calendar during upload. Reads remain save metadata. */
        if(wr && w4.phase==W4_LOAD)user_host_calendar(v);
        return w4.prior_size;
    case W4_PRIOR_CRC:return w4.prior_crc;
    case W4_CMD:
        if(wr)w4.result=w4_control(v);
        return wr?0:W4_ID;
    case W4_PHASE:return w4.phase | (w4.result<<8) |
        (w4.phase==W4_DRAIN?w4.saves.error<<16:0);
    case W4_STATUS:return status;
    case W4_CODE:return w4.phase==W4_DRAIN?(unsigned)user_host_code(USER_EMULATOR):~0u;
    case W4_SESSION:
        if(wr && w4.phase==W4_ACTIVE && v==w4.session)user_host_stop(v);
        return w4.session;
    case W4_DATA:{
        unsigned out=0;
        if(!wr && w4.phase==W4_ACTIVE)
            return (mget(&MEDIA4->shown)<<8)|(mget(&MEDIA4->stick)&63);
        if(wr && w4.phase==W4_LOAD && w4.len){
            if(w4.pos>=w4.len){w4.result=USER_NO_ROOM;w4.len=0;return 0;}
            uint8_t *dst=(void*)AT(W4_ARCHIVE);
            for(unsigned k=0;k<4 && w4.pos<w4.len;k++)dst[w4.pos++]=v>>(24-8*k);
        }else if(!wr && w4.phase==W4_DRAIN){
            uint8_t *src=w4.saves.buffer;
            for(unsigned k=0;k<4 && w4.pos<w4.saves.size;k++)out|=(unsigned)src[w4.pos++]<<(24-8*k);
        }
        return out;
    }
    case W4_SIZE_REG:
        if(wr && w4.phase==W4_LOAD){
            w4.pos=0;
            w4.len=v<=W4_MAX?v:0;
            w4.result=w4.len?USER_OK:USER_NO_ROOM;
        }
        return w4.phase==W4_DRAIN?w4.saves.size:w4.len;
    case W4_CRC:
        if(wr && w4.phase==W4_LOAD)w4.crc=v;
        return w4.phase==W4_DRAIN?w4.saves.crc:w4.crc;
    case W4_GEN:
        /* Upload at most the remainder of one mapped PPC page per trap.
         * No pin across calls, no guest-supplied physical address. */
        if(w4.phase==W4_LOAD){
            if(wr && w4.pos<w4.len){
                unsigned pa=video_translate(v);
                if(pa && direct_frame(pa&~4095u)){
                    unsigned n=4096-(pa&4095),left=w4.len-w4.pos;
                    if(n>left)n=left;
                    const uint8_t *src=(void*)AT(pa);
                    uint8_t *dst=(void*)AT(W4_ARCHIVE);
                    for(unsigned k=0;k<n;k++)dst[w4.pos++]=src[k];
                }
            }
            return w4.pos;
        }
        if(wr && w4.phase==W4_DRAIN)w4.ack=v;
        return w4.phase==W4_DRAIN?w4.saves.generation:0;
    default:return 0;
    }
}
