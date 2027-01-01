/* SPDX-License-Identifier: MPL-2.0 */
#include <exec/debug.h>
#include <utility/hooks.h>
static const void *pcs[20];
static unsigned depth;
static int32 frame(struct Hook *h,struct Task *t,struct StackFrameMsg *msg){
    if(msg->State!=STACK_FRAME_DECODED || depth>=20)return 1;
    pcs[depth++]=msg->MemoryAddress;
    return 0;
}
static int interesting(const char *s){
    if(!s)return 0;
    for(;*s;s++){
        if((s[0]=='F'||s[0]=='f')&&s[1]=='o'&&s[2]=='n'&&s[3]=='t')return 1;
        if(s[0]=='I'&&s[1]=='P'&&s[2]=='r')return 1;
        if(s[0]=='G'&&s[1]=='r'&&s[2]=='i')return 1;
    }
    return 0;
}
static void traces(struct ExecBase *sys,struct ExecIFace *e,struct DOSIFace *d){
    struct DebugIFace *dbg=(void*)e->GetInterface(e,(struct Library*)sys,"debug",1,0);
    struct Hook h={.h_Entry=(void*)frame};
    for(int n=178;n>=1;n--){
        depth=0;
        e->Forbid(e);
        struct Node *node=sys->TaskWait.lh_Head;
        for(int k=1;k<n && node->ln_Succ;k++)node=node->ln_Succ;
        if(!node->ln_Succ){e->Permit(e);continue;}
        struct Task *t=(void*)node;
        if(t && t!=sys->ThisTask){
            send("TASK ");send(t->tc_Node.ln_Name?t->tc_Node.ln_Name:"?");send(" ");number(t->tc_State);send(" wait ");number(t->tc_SigWait);
            if(dbg && t->tc_State==TS_WAIT && (t->tc_SigWait==16||interesting(t->tc_Node.ln_Name)))dbg->StackTrace(dbg,t,&h);
            send("\n");
        }
        e->Permit(e);
        for(unsigned j=0;j<depth;j++){
            struct TagItem tags[]={{TAG_DONE,0}};
            struct DebugSymbol *m=dbg->ObtainDebugSymbol(dbg,pcs[j],tags);
            if(m){send(m->Name?m->Name:"?");send("+");number(m->Offset);dbg->ReleaseDebugSymbol(dbg,m);}
            else number((ULONG)pcs[j]);
            send(" ");
        }
        if(depth)send("\n");
    }
    if(dbg)e->DropInterface(e,(void*)dbg);
}
