/* SPDX-License-Identifier: MPL-2.0
 * The guest sees the D22 register ABI only after a real 4.2 probe. */
extern unsigned rtg3dV3dPrepare(void),rtg3dV3dQuery(unsigned);
extern unsigned rtg3dV3dExecute(unsigned,unsigned,void*(*)(unsigned,int),uint8_t*const*);
void v42_error(const char *reason){say("V42 ");say(reason);put(10);}
static void *gl_guest(unsigned va,int wr){
    unsigned pa=video_translate(va);
    return pa?(void*)AT(pa):NULL;
}
static unsigned gpu_port(struct Video *v,unsigned off,unsigned val,int wr){
    static unsigned addr,len,status,query;
    static int ready;
    if(!ready && *(volatile unsigned*)AT(0x6823003c)==0x01000000){
        asm volatile("dmb ish":::"memory");
        unsigned rc=rtg3dV3dPrepare();
        ready=rc?-1:1;
        say("V42 init ");hex(rc);put(10);
    }
    if(ready!=1)return 0;
    if(off==0x44){if(wr)addr=val;return addr;}
    if(off==0x50){if(wr)query=val;return rtg3dV3dQuery(query);}
    if(off==0x4c)return status;
    if(wr){
        len=val;
        if(v->mapped!=4096){status=1;return len;}
        uint64_t fpsr=GET(fpsr),fpcr=GET(fpcr);
        status=rtg3dV3dExecute(addr,len,gl_guest,gpu_pages);
        SET(fpcr,fpcr);SET(fpsr,fpsr);
        if(status){say("W3D err ");hex(status);put(10);}
    }
    return len;
}
