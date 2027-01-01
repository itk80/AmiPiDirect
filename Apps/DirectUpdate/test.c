/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
static const struct item {const char *live,*next,*old,*bad;} items[]={
    {"a","b","c","d"},{"e","f","g","h"},{"i","j","k","l"},
    {"m","n","o","p"},{"q","r","s","t"},
    {"u","v","w","x"},
    {"y","z","A","B"},
    {"C","D","E","F"},
    {"G","H","I","J"},
    {"K","L","M","N"},
    {"O","P","Q","R"},
    {"S","T","U","V"},
    {"W","X","Y","Z"},
    {"1","2","3","4"},
    {"\200","\201","\202","\203"},
    {"\204","\205","\206","\207"},
    {"\210","\211","\212","\213"},
    {"\214","\215","\216","\217"},
    {"\220","\221","\222","\223"},
    {"\224","\225","\226","\227"},
    {"\230","\231","\232","\233"},
    {"\234","\235","\236","\237"},
    {"\240","\241","\242","\243"},
    {"\244","\245","\246","\247"},
    {"\250","\251","\252","\253"},
    {0}
};
static int exists(const char *);
static int move(const char *,const char *);
static int mark_ready(void);
static int valid(const struct item *,const char *);
static int desktop_ready(void);
static int single;
#define INCLUDED(p) (!single || (p)==items || (p)==items+19 || (p)>=items+23)
#include "state.h"
static int files[256],cut,ready,steps;
static jmp_buf reset;
static int *slot(const char *p){
    const char *names[]={READY,TRIAL,GOOD,BACK,DONE};
    for(int i=0;i<5;i++) if(!strcmp(names[i],p))return files+i;
    assert(strlen(p)==1);
    return files+(unsigned char)*p;
}
static int exists(const char *p){return *slot(p)!=0;}
static int move(const char *a,const char *b){
    if(!exists(a)||exists(b))return 0;
    *slot(b)=*slot(a); *slot(a)=0;
    if(++steps==cut) longjmp(reset,1);
    return 1;
}
static int valid(const struct item *p,const char *name){(void)p;return *slot(name)==2;}
static int desktop_ready(void){return ready;}
static int mark_ready(void){*slot(READY)=1;return 1;}
static void init(void){
    memset(files,0,sizeof files);
    EACH {*slot(p->live)=1; *slot(p->next)=2;}
    ready=steps=cut=0;
}
static void restored(void){
    assert(boot()&&exists(DONE));
    EACH assert(*slot(p->live)==1&&!exists(p->old));
}
#include "fw-ui.h"
int main(void){
    const char *commands[]={"FWINFO","FWBACKUP","FWVERIFY","FWPREVIOUS",
                            "FWSTAGE","FWCHECK","FWTRY","FWCOMMIT"};
    for(int id=FW_INFO;id<=FW_COMMIT;id++){
        const struct fw_op *op=&fw_ops[id-FW_INFO];
        assert(!strcmp(op->cmd,commands[id-FW_INFO]));
        assert(!!op->prompt==(id==FW_STAGE||id==FW_TRY||id==FW_COMMIT));
        assert(id==FW_INFO||op->done);
    }
    puts("PASS firmware GUI commands and confirmation gates");
    init(); *slot("f")=3;assert(!stage()&&!exists(READY));
    init(); assert(stage()); *slot("f")=3;restored(); assert(!exists("c")&&!exists("g"));
    init(); assert(stage()&&boot()&&!confirm());restored();
    init(); ready=1; assert(stage()&&boot()&&confirm()&&exists(GOOD));
    assert(boot()); *slot("c")=0;assert(!request_rollback()&&exists(GOOD));
    *slot("c")=1;assert(request_rollback()&&!confirm());restored();
    for(volatile int n=1;n<=103;n++){
        init(); assert(stage());cut=n;
        if(!setjmp(reset)){boot();boot();assert(0);}
        cut=0;restored();
    }
    single=1;
    for(volatile int n=1;n<=19;n++){
        init(); *slot("e")=7; assert(stage());cut=n;
        if(!setjmp(reset)){boot();boot();assert(0);}
        cut=0;restored();
        assert(*slot("e")==7&&!exists("g")&&!exists("h"));
    }
    puts("PASS DirectUpdate, 103 full and 19 single-package interruption points");
}
