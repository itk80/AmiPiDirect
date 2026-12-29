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
    volatile unsigned *buf=e->AllocVec(e,MAX39,MEMF_CHIP);
#pragma GCC diagnostic pop
    unsigned addr=(uintptr_t)buf;
    unsigned info[]={p[7],addr,buf?e->TypeOfMem(e,(void*)buf):0};
    d->VPrintf(d,"D41 port %08lx MEMF_CHIP %08lx flags %08lx\n",info);
    if(!buf||!(info[2]&MEMF_CHIP)||addr<4096||addr>0x200000-MAX39||info[0]!=ID41)goto out;
    for(unsigned j=0;j<3;j++){
        for(unsigned i=0;i<1024;i++)buf[i]=(0x41234567u+0x10003u*i)^(j*0xaaaaaaaaU);
        __asm__ volatile("sync":::"memory");
        d->Delay(d,8);
        /* CPU0 compares, never copies. No BIND, SEND or RECEIVE. */
        unsigned result=request(d,CHECK41,addr,0,MAX39);
        if(result){d->VPrintf(d,"compare rc %lu\n",&result);goto out;}
    }
    d->PutStr(d,"PASS D41 3 x 4096 automatic physical readback\n");
    rc=0;
out:
    if(buf)e->FreeVec(e,(void*)buf);
    e->DropInterface(e,(struct Interface*)d);
done:
    if(lib)e->CloseLibrary(e,lib);
    return rc;
}
