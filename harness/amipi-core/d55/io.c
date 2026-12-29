/* SPDX-License-Identifier: MPL-2.0
 * DOS file test for the owner-operated CM5. No device I/O. */
#include <dos/dos.h>
#include <exec/execbase.h>
#include <exec/exectags.h>
#include <exec/memory.h>
#include <utility/tagitem.h>
#include <interfaces/exec.h>
#include <interfaces/dos.h>
#include <stdint.h>
#define ROOT "Work:" RUN
#define MAX (4u<<20)
static inline unsigned tick(void){
    unsigned t;
    __asm__ volatile("mftb %0":"=r"(t)::"memory");
    return t;
}
static void fill(unsigned *p,unsigned n,unsigned seed){
    unsigned x=seed;
    for(unsigned i=0;i<n/4;i++){
        x=x*1664525u+1013904223u;
        p[i]=x;
    }
}
#ifdef BATCH
static volatile unsigned *const port=(void*)0x00f70000;
static void sample(unsigned *v){
    for(unsigned i=0;i<6;i++)v[i]=port[50+i];
    v[6]=port[47];
}
#endif
static int trial(struct DOSIFace *d,unsigned *a,unsigned *b,unsigned id,int check){
    char path[]=ROOT "/A";
    path[sizeof(path)-2]+=id;
    unsigned n=id==3?1u<<20:MAX,step=id==3?4096:65536;
    unsigned w=0,r=0,m=0,peak=0;
    fill(a,n,id+1);
    BPTR f=0;
    if(!check){
#ifdef BATCH
        unsigned before[7],stats[7];
        sample(before);
#endif
        unsigned t=tick();
        f=d->Open(d,path,MODE_NEWFILE);
        if(!f)return 0;
        for(unsigned i=0;i<n;i+=step){
            unsigned u=tick();
            if(d->Write(d,f,a+i/4,step)!=(LONG)step)goto fail;
            unsigned dt=tick()-u;
            if(dt>peak)peak=dt;
        }
        if(!d->Close(d,f))return 0;
        w=tick()-t;
#ifdef BATCH
        sample(stats);
        for(unsigned i=0;i<7;i++)if(i!=4)stats[i]-=before[i];
        d->VPrintf(d,"D56 media %lu verify %lu cmp %lu cpu %lu high %lu calls %lu sectors %lu\n",stats);
#endif
    }
    if(id==2){
        /* Replace 256 distinct pages in a permutation across the file. */
        for(unsigned i=0;i<256;i++)
            fill(a+((i*613+17)&1023)*1024,4096,100+i);
        if(!check){
            unsigned t=tick();
            f=d->Open(d,path,MODE_READWRITE);
            if(!f)return 0;
            for(unsigned i=0;i<256;i++){
                unsigned p=((i*613+17)&1023)*4096;
                if(!d->ChangeFilePosition(d,f,p,OFFSET_BEGINNING) ||
                   d->Write(d,f,a+p/4,4096)!=4096)goto fail;
            }
            if(!d->Close(d,f))return 0;
            m=tick()-t;
        }
    }
    for(unsigned j=0;j<n/4;j++)b[j]=~a[j];
    unsigned t=tick();
    f=d->Open(d,path,MODE_OLDFILE);
    if(!f)return 0;
    if(d->GetFileSize(d,f)!=n)goto fail;
    for(unsigned i=0;i<n;i+=step)
        if(d->Read(d,f,b+i/4,step)!=(LONG)step)goto fail;
    if(!d->Close(d,f))return 0;
    r=tick()-t;
    for(unsigned j=0;j<n/4;j++)if(a[j]!=b[j])return 0;
    unsigned values[]={id,n,step,w,r,m,peak};
    d->VPrintf(d,"D55 id %lu bytes %lu step %lu write %lu read %lu scatter %lu peak %lu OK\n",values);
    return 1;
fail:
    d->Close(d,f);
    return 0;
}
int _start(char *args,int len,struct ExecBase *sys){
    struct ExecIFace *e=(void*)sys->MainInterface;
    struct Library *lib=e->OpenLibrary(e,"dos.library",50);
    if(!lib)return 20;
    struct DOSIFace *d=(void*)e->GetInterface(e,lib,"main",1,0);
    uint64_t hz=0;
    struct TagItem cpu[]={{GCIT_TimeBaseSpeed,(ULONG)&hz},{TAG_DONE,0}};
    e->GetCPUInfo(e,cpu);
    int rc=20;
    struct TagItem tags[]={{AVT_Type,MEMF_PRIVATE},{TAG_DONE,0}};
    unsigned *mem=e->AllocVecTagList(e,2*MAX,tags);
    if(!mem||!d||!hz||hz>UINT32_MAX)goto out;
#ifdef BATCH
    if(port[5]!=0x41505344 || port[48]!=0x44353601)goto out;
    port[48]=0xd5600000|BATCH;
    if(port[7]!=BATCH)goto out;
    unsigned config[]={port[7],port[49]};
    d->VPrintf(d,"D56 sectors %lu hz %lu\n",config);
#endif
    int check=len<1||args[0]!='W';
    if(!check){
        BPTR root=d->CreateDir(d,ROOT);
        if(!root)goto out;
        d->UnLock(d,root);
    }
#ifdef MEASURE58
    unsigned first_sgi=port[44];
    unsigned prev[4];
    for(unsigned k=0;k<4;k++)prev[k]=port[40+k];
    unsigned caps[]={port[9]};
    d->VPrintf(d,"D58 caps %08lx\n",caps);
#endif
    unsigned start=tick();
    d->Delay(d,25);
    unsigned values[]={(unsigned)hz,tick()-start,check};
    d->VPrintf(d,"D55 hz %lu delay25 %lu verify %lu\n",values);
    for(unsigned id=0;id<4;id++){
        if(!trial(d,mem,mem+MAX/4,id,check)){
            unsigned err[]={id,d->IoErr(d)};
            d->VPrintf(d,"D55 FAIL id %lu IoErr %lu\n",err);
            goto out;
        }
    }
#ifdef MEASURE58
    unsigned sgi[]={port[44]-first_sgi,port[45]};
    d->VPrintf(d,"D58 sgi %lu target %08lx\n",sgi);
    for(unsigned k=0;k<4;k++)prev[k]=port[40+k]-prev[k];
    d->VPrintf(d,"D58 worker %lu fallback %lu service %lu irq %lu\n",prev);
#endif
    d->PutStr(d,"D55 PASS\n");
    rc=0;
out:
#ifdef BATCH
#ifdef MEASURE58
    if(port[48]==0x44353601)port[48]=0xd5600080;
#else
    if(port[48]==0x44353601)port[48]=0xd5600040;
#endif
#endif
    if(mem)e->FreeVec(e,mem);
    if(d)e->DropInterface(e,(struct Interface*)d);
    e->CloseLibrary(e,lib);
    return rc;
}
