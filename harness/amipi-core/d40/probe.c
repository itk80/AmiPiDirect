/* SPDX-License-Identifier: MPL-2.0 */
#include <dos/dos.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <interfaces/exec.h>
#include <interfaces/dos.h>
#include "../d39/port.h"
static volatile unsigned *const p=(void*)0xf703c0;
static unsigned request(struct DOSIFace *d,unsigned op,unsigned addr,unsigned off,unsigned n){
    if(p[1])return BUSY39;
    p[2]=addr;p[3]=n;p[4]=off;
    __asm__ volatile("sync":::"memory");
    p[1]=op;
    for(unsigned i=0;i<60;i++){
        if(p[1]==2){
            unsigned rc=p[2];
            p[1]=COLLECT39;
            __asm__ volatile("sync":::"memory");
            return rc;
        }
        if(!p[1])return p[2]?p[2]:IO39;
        d->Delay(d,1);
    }
    return TIME39;
}
int _start(char *args,int len,struct ExecBase *sys){
    (void)args;(void)len;
    struct ExecIFace *e=(void*)sys->MainInterface;
    struct Library *lib=e->OpenLibrary(e,"dos.library",50);
    struct DOSIFace *d=lib?(void*)e->GetInterface(e,lib,"main",1,0):0;
    int rc=20;
    if(!d)goto done;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    volatile unsigned *buf=e->AllocVec(e,2*MAX39,MEMF_CHIP);
#pragma GCC diagnostic pop
    unsigned addr=(uintptr_t)buf;
    unsigned info[]={p[6],addr,buf?e->TypeOfMem(e,(void*)buf):0};
    d->VPrintf(d,"D40 port %08lx MEMF_CHIP %08lx flags %08lx\n",info);
    if(!buf||!(info[2]&MEMF_CHIP)||addr<4096||addr>0x200000-2*MAX39||info[0]!=ID40)goto out;
    for(unsigned i=0;i<2048;i++)buf[i]=0;
    unsigned r=request(d,BIND40,addr,0,MAX39);
    if(r){d->VPrintf(d,"bind rc %lu\n",&r);if(r==TIME39)goto keep;goto out;}
    d->Delay(d,6);
    for(unsigned i=0;i<1024;i++)buf[i]=0x12345678u+0x10003u*i;
    __asm__ volatile("sync":::"memory");
    d->Delay(d,8);
    /* Independent readback to a different buffer. No SEND from the source. */
    if(request(d,RECEIVE39,addr+MAX39,0,MAX39))goto release;
    for(unsigned i=0;i<1024;i++)if(buf[1024+i]!=(0x12345678u+0x10003u*i))goto release;
    d->PutStr(d,"PASS auto export 4096\n");
    /* Stimulate the bus from the second buffer, never RECEIVE into the first. */
    for(unsigned i=0;i<1024;i++)buf[1024+i]=~(0x12345678u+0x10003u*i);
    if(request(d,SEND39,addr+MAX39,0,MAX39))goto release;
    for(unsigned t=0;t<25;t++){
        d->Delay(d,1);
        unsigned i=0;
        while(i<1024&&buf[i]==~(0x12345678u+0x10003u*i))i++;
        if(i==1024){d->PutStr(d,"PASS auto import 4096\n");rc=0;break;}
    }
release:
    if(request(d,RELEASE40,addr,0,MAX39))goto keep;
    d->PutStr(d,"PASS release\n");
out:
    if(buf)e->FreeVec(e,(void*)buf);
    goto done;
keep:
    d->PutStr(d,"No acknowledgement, retaining buffer\n");rc=20;
done:
    if(d)e->DropInterface(e,(void*)d);
    if(lib)e->CloseLibrary(e,lib);
    return rc;
}
