/* SPDX-License-Identifier: MPL-2.0 */
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <devices/trackdisk.h>
typedef unsigned char U8;
static volatile uint32_t *const fwreg=(void*)0xf70000;
static struct IOStdReq *fio;
static void fhex(unsigned x){
    if(report)return;
    char b[10]="00000000 ";
    for(int i=7;i>=0;i--,x>>=4)b[i]="0123456789abcdef"[x&15];
    d->PutStr(d,b);
}
static int free_unit(void){
    struct DosList *dl=d->LockDosList(d,LDF_DEVICES|LDF_READ);
    if(!dl)return 0;
    int ok=1;
    while((dl=d->NextDosEntry(d,dl,LDF_DEVICES))){
        BPTR bp=dl->dol_misc.dol_handler.dol_Startup;
        if(!bp || (uint32_t)bp>=0x40000000u)continue;
        struct FileSysStartupMsg *f=(void*)BADDR(bp);
        if(!e->TypeOfMem(e,f)||!e->TypeOfMem(e,f+1)||f->fssm_Unit!=1)continue;
        U8 *s=(void*)BADDR(f->fssm_Device);
        const char name[]="amigappc-sd.device";
        if(!s||!e->TypeOfMem(e,s)||!e->TypeOfMem(e,s+sizeof name)||s[0]<sizeof name-1)continue;
        unsigned i=0;
        while(name[i] && (s[1+i]|32)==(name[i]|32))i++;
        if(!name[i]){ok=0;break;}
    }
    d->UnLockDosList(d,LDF_DEVICES|LDF_READ);
    return ok;
}
static int fsector(unsigned l,unsigned n,U8 *p,int wr){
    if(!n||l>=258048||n>258048-l)return 0;
    while(n){
        unsigned count=n>8?8:n;
        fio->io_Command=wr?CMD_WRITE:CMD_READ;
        fio->io_Data=p;fio->io_Length=count*512;fio->io_Offset=l*512;
        fio->io_Actual=0;fio->io_Flags=0;
        if(wr){if(!free_unit())return 0;fwreg[34]=0x46575550;}
        int err=e->DoIO(e,(struct IORequest*)fio);
        if(wr)fwreg[34]=0;
        if(err||fio->io_Actual!=count*512){
            say("FAT I/O error (sector, code, bytes)",NULL);
            fhex(l);fhex(err);fhex(fio->io_Actual);return 0;
        }
        n-=count;l+=count;p+=count*512;
    }
    return 1;
}
#include "fat32.h"
#include "fw-release.h"
static int fsave(const char *path,U8 *buf,unsigned n){
    if(exists(path)){say("Move the existing backup first: ",path);return 0;}
    BPTR h=d->Open(d,path,MODE_NEWFILE);
    if(!h)return 0;
    int ok=d->Write(d,h,buf,n)==(LONG)n;
    return d->Close(d,h)&&ok;
}
static int fw_run(struct bootfs *b,const char *arg,unsigned gen){
    if(!fscan(b,gen)){say("Boot FAT layout or chain check failed.",NULL);return 0;}
    const struct fw_target *t=&fw_targets[gen-4];
    fhex(firstc(b->live));fhex(fsize32(b->live));
    if(!report)say(b->ini?"Trial present.":"Normal boot.",NULL);
    else if(match(arg,"FWINFO")){
        U8 raw[16];char identity[33];
        for(unsigned j=0;j<4;j++){
            unsigned word=fwreg[36+j];
            for(int k=0;k<4;k++)raw[4*j+k]=word>>(24-8*k);
        }
        fhexstr(identity,raw,16);
        say(b->ini?"Trial staged. Running ID ":"Normal slot. Running ID ",identity);
    }
    if((match(arg,"FWSTAGE")||match(arg,"FWTRY")||match(arg,"FWCOMMIT"))&&
       (exists(READY)||exists(TRIAL)||exists(BACK)||exists("SYS:DirectUpdate/Preparing"))){
        say("Finish the application update before changing firmware.",NULL);return 0;
    }
    if((match(arg,"FWCHECK")||match(arg,"FWTRY")||match(arg,"FWCOMMIT"))&&!b->ini){
        say("No trial staged. Use Stage first.",NULL);return 0;
    }
    if(match(arg,"FWINFO"))return 1;
    if(match(arg,"FWBACKUP")){
        return fget(b,b->live,b->data)&&fsave("RAM:Boot.kernel",b->data,fsize32(b->live))&&
            fsave("RAM:Boot.root",b->root,b->pages*512)&&fsave("RAM:Boot.config",b->config,fsize32(b->cfg))&&
            fsave("RAM:Boot.fat",b->fat,FSZ*512);
    }
    if(match(arg,"FWPREVIOUS"))return b->prev&&fsize32(b->prev)<=FMAX&&
        fget(b,b->prev,b->data)&&fsave("RAM:Boot.previous",b->data,fsize32(b->prev));
    struct fw_target next;char sha[65],id[33];
    if(exists(FW_MANIFEST)){
        if(!frelease(b,&next,sha,id,match(arg,"FWVERIFY"))){say("Check DirectFW.bin, publisher key and source version.",NULL);return 0;}
        t=&next;
    }else if(!match(arg,"FWVERIFY")&&(!fget(b,b->live,b->data)||
             !fdigest(b->data,fsize32(b->live),fw_targets[gen-4].source))){say("Supply RAM:DirectFW.bin for this installed release.",NULL);return 0;}
    if(match(arg,"FWVERIFY"))return fsize32(b->live)==t->size&&fget(b,b->live,b->data)&&fdigest(b->data,t->size,t->sha);
    if(match(arg,"FWSTAGE")){
        if(!read_exact(gen==5?"RAM:direct.gz":"RAM:d2711.img",b->data,t->size)||!free_unit()){say("Check the RAM firmware file and unmount boot FAT.",NULL);return 0;}
        return fstage(b,t);
    }
    if(match(arg,"FWCHECK"))return ftrial(b,t);
    if(match(arg,"FWTRY")){
        if(!ftrial(b,t)||fwreg[35])return 0;
        fwreg[35]=0x54525931;
        for(int i=0;i<50&&fwreg[35]==1;i++)d->Delay(d,1);
        if(fwreg[35]!=2)return 0;
        say("One warm boot requested. Normal config unchanged.",NULL);return 1;
    }
    if(match(arg,"FWCOMMIT")){
        for(unsigned j=0;j<32;j++)
            if("0123456789abcdef"[(fwreg[36+j/8]>>(28-4*(j%8)))&15]!=t->id[j])return 0;
        return desktop_ready()&&free_unit()&&fpromote(b,t);
    }
    return 0;
}
static int fw_action(const char *arg,unsigned gen){
    struct bootfs *b=alloc(sizeof *b);
    if(!b)return 0;
    for(unsigned i=0;i<sizeof *b;i++)((U8*)b)[i]=0;
    b->data=alloc(FMAX);
    int ok=b->data&&fw_run(b,arg,gen);
    if(b->data)e->FreeVec(e,b->data);
    e->FreeVec(e,b);
    return ok;
}
static int firmware(const char *arg){
    unsigned v=fwreg[33];
    fhex(v);fhex(fwreg[18]);
    for(int i=36;i<=39;i++)fhex(fwreg[i]);
    if(!report)d->PutStr(d,"\n");
    if((v!=0x44554604&&v!=0x44554605)||fwreg[18]!=258048||!free_unit()){
        say("Requires Direct FAT support and unmounted unit 1.",NULL);return 0;
    }
    struct MsgPort *mp=e->AllocSysObject(e,ASOT_PORT,0);
    if(!mp)return 0;
    struct TagItem tags[]={{ASOIOR_Size,sizeof(struct IOStdReq)},{ASOIOR_ReplyPort,(uint32_t)mp},{TAG_END,0}};
    fio=e->AllocSysObject(e,ASOT_IOREQUEST,tags);
    int ok=0;
    if(fio){
        if(!e->OpenDevice(e,"amigappc-sd.device",1,(struct IORequest*)fio,0)){
            ok=fw_action(arg,v&255);
            e->CloseDevice(e,(struct IORequest*)fio);
        }else say("Cannot open boot unit.",NULL);
        e->FreeSysObject(e,ASOT_IOREQUEST,fio);
    }
    e->FreeSysObject(e,ASOT_PORT,mp);
    return ok;
}
