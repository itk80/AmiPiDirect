/* SPDX-License-Identifier: MPL-2.0 */
#include <dos/dos.h>
#include <exec/execbase.h>
#include <exec/exectags.h>
#include <exec/io.h>
#include <interfaces/exec.h>
#include <interfaces/dos.h>
#include <devices/trackdisk.h>
#include <utility/tagitem.h>
#include <stdint.h>
int _start(char *args,int len,struct ExecBase *sys){
    (void)args;(void)len;
    struct ExecIFace *e=(void*)sys->MainInterface;
    struct Library *lib=e->OpenLibrary(e,"dos.library",50);
    struct DOSIFace *d=lib?(void*)e->GetInterface(e,lib,"main",1,0):0;
    struct MsgPort *mp=e->AllocSysObject(e,ASOT_PORT,0);
    struct TagItem tags[]={{ASOIOR_Size,sizeof(struct IOStdReq)},{ASOIOR_ReplyPort,(ULONG)mp},{TAG_DONE,0}};
    struct IOStdReq *r=mp?e->AllocSysObject(e,ASOT_IOREQUEST,tags):0;
    volatile uint32_t *p=(void*)0xf70300;
    unsigned a[]={p[5],p[9],p[26],p[25]};
    int rc=20;
    if(d)d->VPrintf(d,"port %08lx caps %08lx units %lu changes %lu\n",a);
    if(d && r && a[0]==0x41505553 && a[1]==0x55530101){
        const char *names[]={"amigappc-usb.device","SYS:Kickstart/amigappc-usb.device"};
        for(unsigned i=0;i<2;i++){
            if(e->OpenDevice(e,names[i],0,(struct IORequest*)r,0))continue;
            r->io_Command=TD_CHANGESTATE;r->io_Length=0;r->io_Data=0;
            int err=e->DoIO(e,(struct IORequest*)r);
            unsigned v[]={i,err,r->io_Actual};
            d->VPrintf(d,"indexed path %lu TD_CHANGESTATE error %ld absent %lu\n",v);
            rc=err?10:0;
            e->CloseDevice(e,(struct IORequest*)r);
            break;
        }
    }
    if(r)e->FreeSysObject(e,ASOT_IOREQUEST,r);
    if(mp)e->FreeSysObject(e,ASOT_PORT,mp);
    if(d)e->DropInterface(e,(void*)d);
    if(lib)e->CloseLibrary(e,lib);
    return rc;
}
