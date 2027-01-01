/* SPDX-License-Identifier: MPL-2.0
 * Keep downloads and verification off the Intuition event loop. The parent
 * retains the segment until DOS signals that the worker has exited. */
#include "fw-ui.h"
static char action[128],result[256];
static int success;
static unsigned local_mask;
static void capture(const char *,const char *);
static int compare_local(void){
    active=local_mask;
    unsigned count=0;
    EACH {
        if(p==items+COUNT-1)continue;
        if(!valid(p,p->live)){
            capture("Differs from image catalog: ",p->live);
            return 0;
        }
        count++;
    }
    capture(count?"Files match the image catalog.":"Component not installed.",NULL);
    return count!=0;
}
static void capture(const char *a,const char *b){
    if(result[0])add(result,sizeof result,"  ");
    add(result,sizeof result,a);
    if(b)add(result,sizeof result,b);
}
static int32 perform(void){
    IExec=e;IDOS=d;
    result[0]=0;
    success=0;
    active=~0u;
    static const struct item original[]={
#include "catalog.h"
    };
    mem_copy(items,original,sizeof original);
    report=capture;
    success=match(action,"CHECK")?compare_local():run(action);
    net_close();
    report=NULL;
    if(action[0]=='F'&&action[1]=='W'&&!success&&!result[0])
        capture("Firmware operation failed. Check files and boot state.",NULL);
    if(action[0]=='F'&&action[1]=='W'&&success){
        for(unsigned j=0;j<=FW_COMMIT-FW_INFO;j++)if(match(action,fw_ops[j].cmd)&&j){
            result[0]=0;capture(fw_ops[j].done,NULL);
        }
    }
    if(!result[0])capture(success?"Operation completed.":"Failed. Check package, signature and transaction state.",NULL);
    return success?0:20;
}
static const char *phase(void){
    return exists(BACK)?"Restoring - restart to recover files":
        exists(TRIAL)?"Trial - waiting for desktop confirmation":
        exists(READY)?"Ready - save your work and restart to apply":
        exists(GOOD)?"Accepted - test before archiving the backup":
        exists(DONE)?"Recovered - archive to finish":"Idle";
}
static void label(struct GadToolsIFace *gt,struct Window *w,struct Gadget *g,const char *s){
    struct TagItem t[]={{GTTX_Text,(uint32)s},{TAG_DONE,0}};
    gt->GT_SetGadgetAttrsA(gt,g,w,NULL,t);
}
static int panel(struct IntuitionIFace *in,struct GadToolsIFace *gt){
    int bit=e->AllocSignal(e,-1);
    if(bit<0)return 0;
    struct Screen *s=in->LockPubScreen(in,NULL);
    struct TagItem none[]={{TAG_DONE,0}};
    APTR vi=s?gt->GetVisualInfoA(gt,s,none):NULL;
    struct Gadget *head=NULL,*gad[TOTAL],*prev=vi?gt->CreateContext(gt,&head):NULL;
    struct Window *w=NULL;
    const char *names[sizeof groups/sizeof *groups+1]={"All components"};
    for(unsigned j=0;groups[j].name;j++)names[j+1]=groups[j].name;
    const char *words[TOTAL]={"AmiPi Direct   /   Software updates","","Component","","SHA-256",
        "Check online","Install","Import RAM","Roll back","Archive","Verify files","Close",
        "Boot firmware   /   SD or eMMC", "Boot info","Back up","Verify active","Get previous",
        "1. Stage","2. Check trial","3. Try once","4. Commit","",""};
    if(!prev)goto end;
    int x=s->WBorLeft+10,y=s->WBorTop+s->RastPort.TxHeight+10;
    int h=s->RastPort.TxHeight+10,span=s->Width-x-s->WBorRight-12;
    if(span>720)span=720;
    int width=x+span+s->WBorRight+10;
    int height=y+13*(h+4)+s->WBorBottom+6;
    if(span<500||height>s->Height)goto end;
    int rows[]={0,1,2,3,4,5,5,5,6,6,6,6,7,8,8,8,8,9,9,9,9,11,12};
    struct NewGadget n={0};
    n.ng_VisualInfo=vi;n.ng_TextAttr=s->Font;
    for(int j=0;j<TOTAL;j++){
        int columns=j>=ONLINE&&j<=DU_IMPORT?3:j>=ROLL&&j<=QUIT?4:1;
        int col=columns==3?j-ONLINE:columns==4?j-ROLL:0;
        if(j>=FW_INFO&&j<=FW_COMMIT){columns=4;col=(j-FW_INFO)%4;}
        int margin=j==CHOOSE||j==HASH?span/4:0;
        n.ng_LeftEdge=x+col*(span+6)/columns+margin;
        n.ng_TopEdge=y+rows[j]*(h+4);
        n.ng_Width=(span+6)/columns-6-margin;n.ng_Height=h;
        n.ng_GadgetID=j;
        int kind=columns>1?BUTTON_KIND:j==CHOOSE?CYCLE_KIND:j==HASH?STRING_KIND:TEXT_KIND;
        n.ng_GadgetText=kind==TEXT_KIND?NULL:(STRPTR)words[j];
        struct TagItem text[]={{GTTX_Text,(uint32)words[j]},{GTTX_CopyText,TRUE},{GTTX_Clipped,TRUE},{TAG_DONE,0}};
        struct TagItem cycle[]={{GTCY_Labels,(uint32)names},{TAG_DONE,0}};
        struct TagItem hash[]={{GTST_MaxChars,65},{TAG_DONE,0}};
        prev=gad[j]=gt->CreateGadgetA(gt,kind,prev,&n,kind==TEXT_KIND?text:j==CHOOSE?cycle:j==HASH?hash:none);
        if(!prev)goto end;
    }
    struct TagItem win[]={{WA_Title,(uint32)"AmiPi Direct   |   DirectUpdate 1.6"},
        {WA_PubScreen,(uint32)s},{WA_Left,(s->Width-width)/2},{WA_Top,(s->Height-height)/2},
        {WA_Width,width},{WA_Height,height},{WA_Gadgets,(uint32)head},{WA_DragBar,TRUE},
        {WA_DepthGadget,TRUE},{WA_CloseGadget,TRUE},{WA_Activate,TRUE},{WA_SmartRefresh,TRUE},
        {WA_IDCMP,IDCMP_CLOSEWINDOW|IDCMP_REFRESHWINDOW|BUTTONIDCMP|CYCLEIDCMP|STRINGIDCMP},{TAG_DONE,0}};
    w=in->OpenWindowTagList(in,NULL,win);
    if(!w)goto end;
    gt->GT_RefreshWindow(gt,w,NULL);
    unsigned done=1u<<bit,port=1u<<w->UserPort->mp_SigBit;
    e->SetSignal(e,0,done);
    const struct component *choice=NULL;
    BPTR lock=0;
    int busy=0,quit=0,changed=1;
    char filename[96],status[128],upper[64];
    unsigned family=fwreg[33];
    int supported=family==0x44554604||family==0x44554605;
    label(gt,w,gad[FW_TITLE],!supported?"Firmware update unavailable on this boot":
        family==0x44554605?"Boot firmware   /   Pi 5 or CM5   /   RAM:direct.gz + DirectFW.bin":
                           "Boot firmware   /   Pi 4 or CM4   /   RAM:d2711.img + DirectFW.bin");
    if(!supported)for(int j=FW_INFO;j<=FW_COMMIT;j++)in->OffGadget(in,gad[j],w,NULL);
    label(gt,w,gad[NOTICE],"Check online or import a signed package from RAM:");
    label(gt,w,gad[DETAIL],exists("SYS:DirectUpdate/Trusted.pub")?"Install stages files for the next boot.":"Publisher key missing. Signed updates unavailable.");
    while(!quit||busy){
        if(changed&&!busy){
            status[0]=0;add(add(status,sizeof status,"Status: "),sizeof status,phase());
            label(gt,w,gad[STATE],status);
            filename[0]=0;add(filename,sizeof filename,"Offline: RAM:");asset(filename,sizeof filename,choice);
            label(gt,w,gad[FILE_NAME],filename);
            changed=0;
        }
        unsigned sig=e->Wait(e,port|done);
        if(busy&&(sig&done)){
            d->UnLock(d,lock);lock=0;
            busy=0;changed=1;
            unsigned cut=str_len(result);
            if(cut>60){
                cut=60;
                while(cut>0&&result[cut-1]!=' ')cut--;
                if(!cut)cut=60;
            }
            mem_copy(upper,result,cut);upper[cut]=0;
            label(gt,w,gad[NOTICE],upper);
            label(gt,w,gad[DETAIL],result[cut]?result+cut:success?"Success":"Operation failed");
            if(supported)for(int j=FW_INFO;j<=FW_COMMIT;j++)in->OnGadget(in,gad[j],w,NULL);
            for(int j=CHOOSE;j<=VERIFY;j++)if(j!=FILE_NAME)in->OnGadget(in,gad[j],w,NULL);
        }
        struct IntuiMessage *m;
        while((m=gt->GT_GetIMsg(gt,w->UserPort))){
            ULONG cls=m->Class,code=m->Code;
            int id=cls==IDCMP_GADGETUP?((struct Gadget *)m->IAddress)->GadgetID:-1;
            gt->GT_ReplyIMsg(gt,m);
            if(cls==IDCMP_REFRESHWINDOW){gt->GT_BeginRefresh(gt,w);gt->GT_EndRefresh(gt,w,TRUE);}
            if(cls==IDCMP_CLOSEWINDOW||id==QUIT){quit=1;continue;}
            if(busy||quit)continue;
            if(id==CHOOSE&&code<sizeof groups/sizeof *groups){
                choice=code?groups+code-1:NULL;changed=1;continue;
            }
            if(id>=FW_INFO&&id<=FW_COMMIT&&supported){
                const struct fw_op *op=&fw_ops[id-FW_INFO];
                if(op->prompt){
                    struct EasyStruct confirm={sizeof confirm,0,"DirectUpdate - Boot firmware",
                        (STRPTR)op->prompt,"Continue|Cancel"};
                    if(in->EasyRequestArgs(in,w,&confirm,NULL,NULL)!=1)continue;
                }
                action[0]=0;add(action,sizeof action,op->cmd);
            }else{
                if(id<ONLINE||id>VERIFY)continue;
                const char *ops[]={"ONLINE","FETCH","IMPORT","ROLLBACK","ARCHIVE","CHECK"};
                action[0]=0;add(action,sizeof action,ops[id-ONLINE]);
                local_mask=choice?choice->slots:ALL_SLOTS;
                if(id<=DU_IMPORT&&choice)add(add(action,sizeof action," "),sizeof action,choice->name);
                if(id<=DU_IMPORT&&!exists("SYS:DirectUpdate/Trusted.pub")){
                    label(gt,w,gad[NOTICE],"Missing publisher key in SYS:DirectUpdate/Trusted.pub");
                    label(gt,w,gad[DETAIL],"No files changed.");
                    continue;
                }
                if(id==DU_IMPORT){
                    char *hex=((struct StringInfo *)gad[HASH]->SpecialInfo)->Buffer;
                    if(str_len(hex)!=64){label(gt,w,gad[NOTICE],"Enter the 64-digit SHA-256 from the publisher.");continue;}
                    add(add(action,sizeof action," "),sizeof action,hex);
                }
                if(id>=FETCH&&id<=ARCH){
                    struct EasyStruct ask={sizeof ask,0,"DirectUpdate",
                        id==ARCH?"Archive the backup and end automatic rollback?":
                        id==ROLL?"Restore the previous update on restart?":"Stage this selection for the next boot?\n%s",
                        "Continue|Cancel"};
                    const char *arg[]={choice?choice->name:names[0]};
                    if(in->EasyRequestArgs(in,w,&ask,NULL,(APTR)arg)!=1)continue;
                }
            }
            lock=d->Lock(d,"SYS:DirectUpdate/Lock",EXCLUSIVE_LOCK);
            if(!lock){
                label(gt,w,gad[NOTICE],"Update service busy or not installed.");
                label(gt,w,gad[DETAIL],"No files changed.");
                continue;
            }
            label(gt,w,gad[NOTICE],"Working... Please wait before restarting.");
            label(gt,w,gad[DETAIL],action);
            struct TagItem proc[]={{NP_Entry,(uint32)perform},{NP_Name,(uint32)"DirectUpdate worker"},
                {NP_StackSize,131072},{NP_NotifyOnDeathSigTask,(uint32)e->FindTask(e,NULL)},
                {NP_NotifyOnDeathSignalBit,bit},{TAG_DONE,0}};
            busy=d->CreateNewProc(d,proc)!=NULL;
            if(!busy){d->UnLock(d,lock);lock=0;label(gt,w,gad[NOTICE],"Cannot start the update worker.");continue;}
            for(int j=FW_INFO;j<=FW_COMMIT;j++)in->OffGadget(in,gad[j],w,NULL);
            for(int j=CHOOSE;j<=VERIFY;j++)if(j!=FILE_NAME)in->OffGadget(in,gad[j],w,NULL);
        }
    }
    in->CloseWindow(in,w);
end:
    if(head)gt->FreeGadgets(gt,head);
    if(vi)gt->FreeVisualInfo(gt,vi);
    if(s)in->UnlockPubScreen(in,NULL,s);
    e->FreeSignal(e,bit);
    return w!=NULL;
}
static int gui(void){
    struct Library *a=e->OpenLibrary(e,"intuition.library",50),*b=e->OpenLibrary(e,"gadtools.library",50);
    struct IntuitionIFace *in=a?(void*)e->GetInterface(e,a,"main",1,NULL):NULL;
    struct GadToolsIFace *gt=b?(void*)e->GetInterface(e,b,"main",1,NULL):NULL;
    int ok=in&&gt&&panel(in,gt);
    if(gt)e->DropInterface(e,(struct Interface*)gt);
    if(in)e->DropInterface(e,(struct Interface*)in);
    if(b)e->CloseLibrary(e,b);
    if(a)e->CloseLibrary(e,a);
    return ok;
}
